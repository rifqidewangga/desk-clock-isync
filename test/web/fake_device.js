"use strict";
// Stands in for the clock: the same paths, fields and error texts as src/web_ui.cpp.
// Keep both in step, because the tests only prove that the page works with this copy.
const fs = require("node:fs");
const http = require("node:http");
const path = require("node:path");

const PAGE = path.join(__dirname, "../../web/index.html");
const NETWORKS = [
  { ssid: "Workshop", rssi: -48, security: "password" },
  { ssid: "<img src=x onerror=window.attacked=true>", rssi: -66, security: "password" },
  { ssid: "Guest", rssi: -70, security: "open" },
];

class FakeDevice {
  mode = "online";              // "setup", "online", "recovery" or "offline"
  adminPassword = "adminpass1";
  ssid = "Workshop";
  hostname = "desk-clock";
  session = "signed-in";
  time = "2026-12-26T08:41:07"; // null: the time is not known
  clockChip = "ok";             // "ok", "not set" or "not found"
  timeSync = "done";            // "none", "done" or "refused"
  syncedAt = "2026-12-26T08:12:30";
  internetTime = "2026-12-26T09:41:07"; // only sent while timeSync is "refused"
  utcOffset = 420;
  plan = { day: { display: 6, strip: 0 }, night: { display: 1, strip: 100 }, nightFrom: 18, nightTo: 6 };
  previews = [];
  strip = { effect: "steady", color: "#ffc946", speed: 5 };
  stripPreviews = [];
  saveError = "";
  join = { state: "idle" };
  networkRequests = 0;
  down = false;                 // true: drop every connection
  requests = [];                // every change that was asked for, as "METHOD /path"
  version = "1.0.0";
  build = "11".repeat(6);
  received = Buffer.alloc(0);   // the firmware file that arrived

  // What an update does: "works", "is cut off", or an error text.
  update = "works";
  nextVersion = "1.1.0";
  nextBuild = "22".repeat(6);

  async start() {
    this.http = http.createServer((request, response) => this.#handle(request, response));
    await new Promise((resolve) => this.http.listen(0, "127.0.0.1", resolve));
    this.url = `http://127.0.0.1:${this.http.address().port}/`;
    return this;
  }

  stop() {
    this.http.closeAllConnections();
    this.http.close();
  }

  async #handle(request, response) {
    if (this.down) return request.socket.destroy();
    const pieces = [];
    let size = 0;
    try {
      for await (const piece of request) {
        pieces.push(piece);
        size += piece.length;
        if (request.url === "/api/update" && this.update === "is cut off" && size > 100000) return request.socket.destroy();
      }
    } catch {
      return;   // the browser gave up
    }
    const reply = (status, body, headers = {}) => {
      response.writeHead(status, { "Content-Type": "application/json", ...headers });
      response.end(JSON.stringify(body));
    };
    this.#answer(request, Buffer.concat(pieces), response, reply);
  }

  #answer(request, raw, response, reply) {
    const key = `${request.method} ${request.url}`;
    const ok = (headers) => reply(200, { ok: true }, headers);
    const refuse = (status, error) => reply(status, { error });
    const body = raw.length && key !== "POST /api/update" ? JSON.parse(raw) : {};
    if (request.method !== "GET") this.requests.push(key);

    const signedIn = this.mode !== "online"
      || (this.session !== "" && (request.headers.cookie || "").includes(`dc_session=${this.session}`));

    switch (key) {
      case "GET /":
        response.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
        return response.end(fs.readFileSync(PAGE));
      case "GET /api/state":
        return reply(200, {
          mode: this.mode, authorized: signedIn, hostname: this.hostname, device: "DeskClock-BA77",
          version: this.version, build: this.build,
          ...(signedIn && { ssid: this.ssid, uptime: 93784, clockChip: this.clockChip, timeSync: this.timeSync, utcOffset: this.utcOffset }),
          ...(signedIn && this.time && { time: this.time }),
          ...(signedIn && this.syncedAt && { syncedAt: this.syncedAt }),
          ...(signedIn && this.timeSync === "refused" && { internetTime: this.internetTime }),
          ...(signedIn && this.mode === "online" && { ip: "192.168.1.50", rssi: -58 }),
        });
      case "GET /api/join":
        return reply(200, this.join);
      case "POST /api/login":
        if (body.password !== this.adminPassword) return refuse(401, "Wrong password.");
        this.session = "signed-in";
        return ok({ "Set-Cookie": `dc_session=${this.session}; Path=/; HttpOnly; SameSite=Strict` });
      case "POST /api/logout":
        this.session = "";
        return ok();
    }
    if (!signedIn) return refuse(401, "Please sign in.");

    switch (key) {
      case "POST /api/join":
        this.join = { state: "connecting" };
        setTimeout(() => this.#finishJoin(body), 800);
        return ok();
      case "GET /api/networks": {
        const scanning = this.networkRequests++ < 1;
        return reply(200, { scanning, networks: scanning ? [] : NETWORKS });
      }
      case "POST /api/networks/scan":
        this.networkRequests = 0;
        return ok();
      case "GET /api/brightness":
        return reply(200, { ...this.plan, now: "day", ...(this.time && { time: this.time }) });
      case "POST /api/brightness":
        if (this.saveError) return refuse(500, this.saveError);
        this.plan = body;
        return ok();
      case "POST /api/brightness/preview":
        this.previews.push(body);
        return ok();
      case "GET /api/strip":
        return reply(200, this.strip);
      case "POST /api/strip":
        if (this.saveError) return refuse(500, this.saveError);
        this.strip = body;
        return ok();
      case "POST /api/strip/preview":
        this.stripPreviews.push(body);
        return ok();
      case "POST /api/offline":
        if (this.saveError) return refuse(500, this.saveError);
        if (this.mode === "setup" && !(body.adminPassword.length >= 8)) return refuse(400, "The admin password needs 8 to 63 letters.");
        if (this.mode === "setup") this.adminPassword = body.adminPassword;
        this.mode = "offline";
        this.ssid = this.session = "";
        return reply(200, this.#setTime(body));
      case "POST /api/time":
        if (this.saveError) return refuse(500, this.saveError);
        return reply(200, this.#setTime(body));
      case "POST /api/internet-time":
        if (this.timeSync !== "refused") return refuse(409, "There is no refused internet time any more.");
        if (this.saveError) return refuse(500, this.saveError);
        this.time = this.syncedAt = this.internetTime;
        this.timeSync = "done";
        return ok();
      case "POST /api/settings":
        if (body.newPassword && body.currentPassword !== this.adminPassword) return refuse(403, "The current password is wrong.");
        if (body.utcOffset !== undefined && this.saveError) return refuse(500, this.saveError);
        if (body.utcOffset !== undefined) this.utcOffset = body.utcOffset;
        if (body.hostname) this.hostname = body.hostname;
        if (body.newPassword) this.adminPassword = body.newPassword;
        return ok();
      case "POST /api/factory-reset":
        return ok();
      case "POST /api/update":
        this.received = raw;
        if (this.update !== "works") return refuse(400, this.update);
        ok();
        return this.#restart();
    }
    refuse(404, "Not found.");
  }

  #setTime(body) {
    this.setTo = body.utc;
    this.time = new Date((body.utc + this.utcOffset * 60) * 1000).toISOString().slice(0, 19);
    if (this.clockChip === "not set") this.clockChip = "ok";
    return { time: this.time, kept: this.clockChip === "ok" };
  }

  #finishJoin({ ssid, password, adminPassword }) {
    if (password === "wrongwrong") {
      this.join = { state: "failed", error: "The network refused the connection. Check the Wi-Fi password." };
      return;
    }
    if (this.mode === "setup") this.adminPassword = adminPassword;
    this.ssid = ssid;
    this.mode = "online";
    this.session = "";
    this.join = { state: "connected", ip: "192.168.1.50", hostname: this.hostname };
  }

  #restart() {
    setTimeout(() => {
      this.down = true;
      this.session = "";   // sign-ins do not survive a restart
      this.http.closeAllConnections();
    }, 1000);
    setTimeout(() => {
      this.down = false;
      this.version = this.nextVersion;
      this.build = this.nextBuild;
    }, 4000);
  }
}

// A file with the same label as real firmware, see src/firmware_updater.cpp.
function makeFirmware(version, build, size = 450000) {
  const file = Buffer.alloc(size, 0x5a);
  file[0] = 0xe9;
  file.write(`@DESKCLOCK-FW|${version}|${build}|`, 300001);
  return file;
}

module.exports = { FakeDevice, makeFirmware };
