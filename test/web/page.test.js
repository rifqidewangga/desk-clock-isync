"use strict";
// Opens web/index.html in Chrome and uses it like a person would, against fake_device.js.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { after, before, describe, test } = require("node:test");
const puppeteer = require("puppeteer-core");
const { FakeDevice, makeFirmware } = require("./fake_device.js");

const BUILD_FOLDER = path.join(__dirname, "../../.pio/build");
const files = fs.mkdtempSync(path.join(os.tmpdir(), "desk-clock-test-"));
let browser;

before(async () => {
  const chrome = process.env.CHROME;   // needed for Chromium, or Chrome in an unusual place
  browser = await puppeteer.launch(chrome ? { executablePath: chrome } : { channel: "chrome" });
});

after(async () => {
  await browser?.close();
  fs.rmSync(files, { recursive: true, force: true });
});

// Every test gets its own device and its own browser profile, so they can run at the same time.
function pageTest(name, setUp, run) {
  test(name, async (t) => {
    const device = await new FakeDevice().start();
    Object.assign(device, setUp);
    const context = await browser.createBrowserContext();
    try {
      const page = await context.newPage();
      const problems = [];
      page.on("pageerror", (error) => problems.push(error.message));
      page.setDefaultTimeout(15000);
      await page.setViewport({ width: 390, height: 844 });
      if (device.mode === "online" && device.session) await page.setCookie({ name: "dc_session", value: device.session, url: device.url });
      await page.goto(device.url);
      await run(new Screen(page), device, t);
      assert.deepEqual(problems, [], "script errors");
    } finally {
      await context.close();
      device.stop();
    }
  });
}

class Screen {
  constructor(page) {
    this.page = page;
  }
  see(selector) { return this.page.waitForSelector(selector, { visible: true }); }
  until(condition, ...values) { return this.page.waitForFunction(condition, {}, ...values); }
  click(selector) { return this.page.click(selector); }
  text(selector) { return this.page.$eval(selector, (node) => node.textContent); }
  value(selector) { return this.page.$eval(selector, (node) => node.value); }
  count(selector) { return this.page.$$eval(selector, (nodes) => nodes.length); }
  untilText(selector, part) {
    return this.until((s, p) => document.querySelector(s)?.textContent.includes(p), selector, part);
  }
  untilCount(selector, count) {
    return this.until((s, n) => document.querySelectorAll(s).length === n, selector, count);
  }
  async fill(selector, text) {
    await this.page.$eval(selector, (node) => { node.value = ""; });
    await this.page.type(selector, text);
  }
  async openSettings() {
    await this.see("#view-brightness");
    await this.click("[data-go=settings]");
    await this.until(() => document.querySelector("#about").children.length > 0);
  }
  // Presses an arrow key on a slider, like a person who uses the keyboard.
  async slide(selector, key, times) {
    await this.page.focus(selector);
    for (let i = 0; i < times; i++) await this.page.keyboard.press(key);
  }
  async chooseFile(file) {
    await (await this.page.$("#firmware")).uploadFile(file);
  }
  async fitsWidth() {
    assert.ok(await this.page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), "the page scrolls sideways");
  }
}

const brightnessLoaded = (screen) => screen.untilText("#now", "on the clock");

function firmwareFile(name, content) {
  const file = path.join(files, name);
  fs.writeFileSync(file, content);
  return file;
}

describe("web page", { concurrency: 6 }, () => {
  pageTest("first setup, from the hotspot to signing in", { mode: "setup", session: "", ssid: "" }, async (screen, device) => {
    await screen.see("#view-wifi");
    await screen.untilCount("#networks button", 4);
    assert.equal(await screen.page.evaluate(() => window.attacked), undefined, "a network name must not run as code");

    await screen.fill("#admin-password", "adminpass1");
    await screen.click("#wifi-form .primary");
    assert.match(await screen.text("#wifi-error"), /Choose a Wi-Fi network/);

    await screen.click("#networks button");
    await screen.fill("#wifi-password", "wrongwrong");
    await screen.fitsWidth();
    await screen.click("#wifi-form .primary");
    await screen.see("#view-joining");
    await screen.untilText("#wifi-error", "Check the Wi-Fi password");

    await screen.see("#wifi-form");
    await screen.fill("#wifi-password", "rightright");
    await screen.click("#wifi-form .primary");
    await screen.see("#view-joining");
    device.down = true;   // the hotspot drops out while the radio changes channel
    setTimeout(() => (device.down = false), 2500);
    await screen.see("#view-joined");
    assert.equal(await screen.text("#joined-name"), "http://desk-clock.local");
    assert.equal(await screen.text("#joined-ip"), "http://192.168.1.50");
    await screen.fitsWidth();

    await screen.page.reload();
    await screen.see("#view-login");
    await screen.fill("#login-password", "wrong");
    await screen.page.keyboard.press("Enter");
    await screen.untilText("#login-error", "Wrong password");
    await screen.fill("#login-password", "adminpass1");
    await screen.page.keyboard.press("Enter");
    await screen.see("#view-brightness");
  });

  pageTest("changing the brightness", {}, async (screen, device) => {
    await brightnessLoaded(screen);
    assert.match(await screen.text("#now"), /08:41 on the clock, so the day brightness/);
    assert.equal(await screen.text("#day-display-text"), "6 of 16");
    assert.equal(await screen.text("#day-strip-text"), "Off");
    assert.equal(await screen.text("#night-strip-text"), "100%");
    assert.equal(await screen.count("#save-brightness:disabled"), 1, "nothing to save yet");
    await screen.fitsWidth();

    await screen.slide("#night-strip", "ArrowLeft", 3);
    assert.equal(await screen.text("#night-strip-text"), "97%");
    await screen.slide("#night-display", "ArrowLeft", 1);
    assert.equal(await screen.text("#night-display-text"), "Off");
    await screen.page.select("#night-from", "21");
    for (let i = 0; i < 100 && device.previews.at(-1)?.display !== 0; i++) await new Promise((resolve) => setTimeout(resolve, 20));
    assert.deepEqual(device.previews.at(-1), { display: 0, strip: 97 }, "the last position of the slider is shown on the clock");
    assert.ok(!device.requests.includes("POST /api/brightness"), "not saved before it is asked for");

    await screen.page.evaluate(() => refreshBrightness());
    assert.equal(await screen.text("#night-strip-text"), "97%", "a refresh keeps what was entered");

    device.saveError = "Could not save to flash.";
    await screen.click("#save-brightness");
    await screen.untilText("#brightness-result", "Could not save");
    assert.equal(await screen.count("#save-brightness:disabled"), 0);
    device.saveError = "";
    await screen.click("#save-brightness");
    await screen.untilText("#brightness-result", "Saved.");
    assert.deepEqual(device.plan, { day: { display: 6, strip: 0 }, night: { display: 0, strip: 97 }, nightFrom: 21, nightTo: 6 });
    assert.equal(await screen.count("#save-brightness:disabled"), 1);

    await screen.page.select("#night-to", "21");
    await screen.see("#no-night");
    await screen.click("#undo-brightness");
    assert.equal(await screen.value("#night-to"), "6");
    assert.equal(await screen.count("#no-night:not([hidden]), #undo-brightness:not([hidden])"), 0);
  });

  pageTest("a value that a script has set is not an unsaved change", { plan: { day: { display: 3, strip: 37 }, night: { display: 1, strip: 1 }, nightFrom: 0, nightTo: 0 } }, async (screen) => {
    await brightnessLoaded(screen);
    assert.equal(await screen.text("#day-strip-text"), "37%");
    assert.equal(await screen.count("#save-brightness:disabled"), 1);
    await screen.see("#no-night");
  });

  const until = async (condition) => {   // for the fake device. screen.until() looks at the page
    for (let i = 0; i < 150 && !condition(); i++) await new Promise((resolve) => setTimeout(resolve, 20));
  };
  const chooseEffect = (screen, effect) => screen.click(`#effects input[value=${effect}]`);

  pageTest("color and effect of the LED strip", {}, async (screen, device) => {
    await brightnessLoaded(screen);
    assert.equal(await screen.value("#effects input:checked"), "steady");
    assert.equal(await screen.value("#colors [aria-pressed=true]"), "#ffc946");
    assert.match(await screen.text("#strip-note"), /off by day/);
    assert.equal(await screen.count("#save-strip:disabled"), 1, "nothing to save yet");
    const shown = (selector) => screen.page.$eval(selector, (node) => node.offsetParent !== null);
    assert.deepEqual([await shown("#color-field"), await shown("#speed-field")], [true, false], "steady has no speed");

    await screen.click("#colors [title=Blue]");
    await until(() => device.stripPreviews.length);
    assert.deepEqual(device.stripPreviews.at(-1), { effect: "steady", color: "#0000ff", speed: 5 }, "the clock shows it at once");
    await chooseEffect(screen, "rainbow");
    assert.deepEqual([await shown("#color-field"), await shown("#speed-field")], [false, true], "the rainbow has its own colors");
    await chooseEffect(screen, "breathe");
    assert.deepEqual([await shown("#color-field"), await shown("#speed-field")], [true, true]);
    await screen.slide("#strip-speed", "ArrowRight", 3);
    assert.equal(await screen.text("#strip-speed-text"), "8 of 10");
    await screen.page.$eval("#strip-color", (node) => {   // the color picker itself is a part of the browser
      node.value = "#123abc";
      node.dispatchEvent(new Event("input", { bubbles: true }));
    });
    assert.equal(await screen.count("#colors [aria-pressed=true]"), 0);
    const wanted = { effect: "breathe", color: "#123abc", speed: 8 };
    await until(() => device.stripPreviews.at(-1).color === "#123abc");
    assert.deepEqual(device.stripPreviews.at(-1), wanted);
    assert.ok(!device.requests.includes("POST /api/strip"), "not saved before it is asked for");
    assert.equal(await screen.count("#save-brightness:disabled"), 1, "the brightness has not changed");

    await screen.page.evaluate(() => refreshBrightness());
    assert.equal(await screen.value("#effects input:checked"), "breathe", "a refresh keeps what was entered");
    await screen.fitsWidth();
    device.saveError = "Could not save to flash.";
    await screen.click("#save-strip");
    await screen.untilText("#strip-result", "Could not save");
    device.saveError = "";
    await screen.click("#save-strip");
    await screen.untilText("#strip-result", "Saved.");
    assert.deepEqual(device.strip, wanted);
    assert.equal(await screen.count("#save-strip:disabled"), 1);

    await chooseEffect(screen, "candle");
    await screen.click("#undo-strip");
    assert.equal(await screen.value("#effects input:checked"), "breathe");
    await until(() => device.stripPreviews.at(-1).effect === "breathe" && device.stripPreviews.length > 5);
    assert.deepEqual(device.stripPreviews.at(-1), wanted, "the clock goes back too");

    await screen.slide("#day-strip", "ArrowRight", 1);
    await screen.click("#save-brightness");
    await screen.until(() => document.querySelector("#strip-note").hidden);
  });

  pageTest("no answer from the device", {}, async (screen, device) => {
    await brightnessLoaded(screen);
    device.down = true;
    await screen.page.evaluate(() => refreshBrightness());
    await screen.see("#offline");
    device.down = false;
    await screen.page.evaluate(() => refreshBrightness());
    await screen.until(() => document.querySelector("#offline").hidden);
  });

  const about = (screen) => screen.page.$$eval("#about dd", (nodes) => nodes.map((node) => node.textContent));

  pageTest("firmware version and clock status", {}, async (screen, device) => {
    await screen.openSettings();
    assert.deepEqual(await about(screen), ["1.0.0", "111111111111", "26 Dec 08:41", "Working", "Last checked 26 Dec 08:12"]);
    await screen.fitsWidth();

    Object.assign(device, { time: null, clockChip: "not set", timeSync: "none", syncedAt: null });
    await screen.page.evaluate(() => refreshSettings());
    assert.deepEqual((await about(screen)).slice(2), ["Not known yet", "Waiting for the time", "No answer yet"]);
    device.clockChip = "not found";
    await screen.page.evaluate(() => refreshSettings());
    assert.equal((await about(screen))[3], "Not found. Check its wires.");
    await screen.fitsWidth();

    await screen.click("[data-go=brightness]");
    await screen.untilText("#now", "does not know the time yet");
  });

  pageTest("using a refused internet time", {}, async (screen, device) => {
    const visible = () => screen.page.$eval("#use-internet-time", (node) => node.offsetParent !== null);
    await screen.openSettings();
    assert.equal(await visible(), false, "no button while the times agree");

    // A year apart, so the page has to show the year.
    Object.assign(device, { timeSync: "refused", time: "2025-12-26T09:41:07", saveError: "The clock chip did not take the new time." });
    await screen.page.evaluate(() => refreshSettings());
    assert.deepEqual((await about(screen)).slice(2), ["26 Dec 2025 09:41", "Working", "26 Dec 2026 09:41, not used"]);
    assert.equal(await visible(), true);
    await screen.fitsWidth();

    await screen.fill("#hostname", "bedroom-clock");
    await screen.click("#use-internet-time");
    await screen.untilText("#refused-result", "did not take the new time");
    await screen.see("#use-internet-time:enabled");
    assert.equal(device.timeSync, "refused");

    device.saveError = "";
    await screen.click("#use-internet-time");
    await screen.untilText("#refused-result", "now uses the internet time");
    await screen.until(() => document.querySelector("#refused").hidden);
    assert.deepEqual((await about(screen)).slice(2), ["26 Dec 09:41", "Working", "Last checked 26 Dec 09:41"]);
    assert.equal(await screen.value("#hostname"), "bedroom-clock", "a name that is not saved yet stays");

    // The clock has corrected itself while the page still showed the button.
    device.timeSync = "refused";
    await screen.page.evaluate(() => refreshSettings());
    device.timeSync = "done";
    await screen.click("#use-internet-time");
    await screen.untilText("#refused-result", "no refused internet time any more");
    await screen.until(() => document.querySelector("#refused").hidden);
  });

  const useWithoutWifi = (screen) => screen.click("[name=use][value=offline]");

  pageTest("first setup without Wi-Fi", { mode: "setup", session: "", ssid: "", time: null, syncedAt: null, clockChip: "not set" }, async (screen, device) => {
    await screen.see("#networks");
    await useWithoutWifi(screen);
    assert.equal(await screen.page.$eval("#networks", (node) => node.offsetParent), null, "no list of networks");
    assert.equal(await screen.text("#connect"), "Finish");
    assert.match(await screen.text("#use-note"), /own Wi-Fi network, DeskClock-BA77\. Join it with the admin password/);
    await screen.fitsWidth();
    await screen.fill("#admin-password", "adminpass1");
    await screen.click("#connect");
    await screen.see("#view-standalone");
    assert.deepEqual([device.mode, device.adminPassword], ["offline", "adminpass1"]);
    assert.ok(Math.abs(device.setTo - Date.now() / 1000) < 10, "the time of this computer, in UTC");
    assert.match(await screen.text("#standalone-time"), new RegExp(`now says .*${device.time.slice(11, 16)}\\.$`));
    assert.match(await screen.text("#standalone-device"), /DeskClock-BA77/);
    await screen.fitsWidth();

    // Back on the network of the device: no sign-in, and no question about Wi-Fi.
    await screen.page.reload();
    await screen.see("#view-brightness");
    await screen.openSettings();
    assert.match(await screen.text("#info"), /Not used/);
    assert.doesNotMatch(await screen.text("#about"), /Internet time/);
    assert.equal(await screen.count("#name-form:not([hidden])"), 0);
    await screen.fitsWidth();

    await screen.fill("#current-password", "adminpass1");
    await screen.fill("#new-password", "adminpass2");
    await screen.click("#password-form button");
    await screen.untilText("#password-result", "Now join the Wi-Fi network");

    // Wi-Fi after all.
    await screen.click("#change-wifi");
    await screen.untilCount("#networks button", 4);
    assert.equal(await screen.count("#use-field:not([hidden])"), 0);
    assert.equal(await screen.page.$eval("#admin-field", (node) => node.offsetParent), null, "it already has an admin password");
    await screen.see("#wifi-cancel");
    await screen.click("#networks button");
    await screen.fill("#wifi-password", "wrongwrong");
    await screen.click("#connect");
    await screen.untilText("#wifi-error", "Check the Wi-Fi password");
    assert.equal(device.mode, "offline", "nothing has changed");
    await screen.fill("#wifi-password", "rightright");
    await screen.click("#connect");
    await screen.see("#view-joined");
    assert.equal(device.mode, "online");
  });

  pageTest("giving up on Wi-Fi", { mode: "recovery" }, async (screen, device) => {
    await screen.see("#view-wifi");
    await useWithoutWifi(screen);
    assert.equal(await screen.page.$eval("#admin-field", (node) => node.offsetParent), null, "the admin password stays");
    assert.equal(await screen.text("#connect"), "Use without Wi-Fi");
    await screen.fitsWidth();
    await screen.click("[name=use][value=wifi]");
    await screen.see("#networks");
    await useWithoutWifi(screen);
    await screen.click("#connect");
    await screen.see("#view-standalone");
    assert.deepEqual([device.mode, device.adminPassword], ["offline", "adminpass1"]);
  });

  pageTest("setting the time without Wi-Fi", { mode: "recovery", time: null, syncedAt: null, timeSync: "none", clockChip: "not set" }, async (screen, device) => {
    await screen.see("#view-wifi");
    await screen.click("[data-go=settings]");
    await screen.untilText("#about", "Waiting for the time");
    await screen.fill("#hostname", "barn-clock");
    await screen.click("#set-time");
    await screen.untilText("#time-result", "The clock now says");
    assert.ok(Math.abs(device.setTo - Date.now() / 1000) < 10, "the time of this computer, in UTC");
    assert.match(await screen.text("#time-result"), new RegExp(`${device.time.slice(11, 16)}\\.$`));
    await screen.untilText("#about", "Working");
    assert.equal(await screen.count("#time-result.bad, #set-time:disabled"), 0);
    assert.equal(await screen.value("#hostname"), "barn-clock", "a name that is not saved yet stays");
    await screen.fitsWidth();

    device.clockChip = "not found";
    await screen.click("#set-time");
    await screen.untilText("#time-result", "the clock chip does not work, so the time is lost without power");
    assert.equal(await screen.count("#time-result.bad"), 1);
    await screen.fitsWidth();

    device.saveError = "The clock chip did not take the new time.";
    await screen.click("#set-time");
    await screen.untilText("#time-result", "did not take the new time");
  });

  pageTest("choosing the time zone", {}, async (screen, device) => {
    const chosen = () => screen.page.$eval("#utc-offset", (node) => node.selectedOptions[0].label);
    await screen.openSettings();
    await screen.untilCount("#utc-offset option", 40);
    assert.equal(await chosen(), "UTC+7");
    const labels = await screen.page.$$eval("#utc-offset option", (nodes) => nodes.map((node) => node.label));
    assert.deepEqual([labels[0], ...labels.slice(11, 17), labels.at(-1)],
      ["UTC-12", "UTC-3", "UTC-2:30", "UTC-2", "UTC-1", "UTC+0", "UTC+1", "UTC+14"]);
    await screen.fitsWidth();

    await screen.page.select("#utc-offset", "480");
    device.saveError = "Could not save to flash.";
    await screen.click("#zone-form button");
    await screen.untilText("#zone-result", "Could not save");
    assert.equal(device.utcOffset, 420);
    Object.assign(device, { saveError: "", time: "2026-12-26T09:41:07" });
    await screen.click("#zone-form button");
    await screen.untilText("#zone-result", "It is 09:41 on the clock");
    assert.equal(device.utcOffset, 480);
    assert.equal((await about(screen))[2], "26 Dec 09:41");

    device.utcOffset = 435;
    await screen.page.evaluate(() => refreshSettings());
    assert.equal(await chosen(), "UTC+7:15", "a value that a script has set");
  });

  pageTest("changing settings", {}, async (screen, device) => {
    await screen.openSettings();
    await screen.fill("#hostname", "bedroom-clock");
    await screen.click("#name-form button");
    await screen.untilText("#name-result", "http://bedroom-clock.local");

    await screen.fill("#current-password", "wrong");
    await screen.fill("#new-password", "newpass123");
    await screen.click("#password-form button");
    await screen.untilText("#password-result", "current password is wrong");
    assert.equal(device.adminPassword, "adminpass1");

    await screen.click("#change-wifi");
    await screen.see("#wifi-cancel");
    assert.equal(await screen.page.$eval("#admin-field", (node) => node.offsetParent), null, "no admin password after the setup");
    await screen.untilCount("#networks button", 4);
    await screen.click("#wifi-cancel");
    await screen.see("#view-settings");

    await screen.click("#reset");
    await screen.see("#confirm-dialog");
    await screen.click("#confirm-yes");
    await screen.see("#view-erased");
    assert.equal(await screen.text("#erased-device"), "DeskClock-BA77");
  });

  pageTest("when Wi-Fi is gone", { mode: "recovery" }, async (screen) => {
    await screen.see("#view-wifi");
    assert.match(await screen.text("#wifi-intro"), /cannot reach "Workshop"/);
    await screen.click("[data-go=brightness]");
    await brightnessLoaded(screen);
  });

  pageTest("signing out", {}, async (screen) => {
    await screen.openSettings();
    await screen.click("#logout");
    await screen.see("#view-login");
  });

  pageTest("narrow phones and wide dark screens", {}, async (screen) => {
    await screen.page.setViewport({ width: 320, height: 640 });
    await brightnessLoaded(screen);
    await screen.fitsWidth();
    await screen.openSettings();
    await screen.fitsWidth();
    const background = () => screen.page.evaluate(() => getComputedStyle(document.body).backgroundColor);
    const light = await background();
    await screen.page.emulateMediaFeatures([{ name: "prefers-color-scheme", value: "dark" }]);
    await screen.page.setViewport({ width: 1100, height: 800 });
    await screen.fitsWidth();
    assert.notEqual(await background(), light);
  });

  pageTest("only firmware for this device can be chosen", {}, async (screen, device) => {
    await screen.openSettings();
    assert.equal(await screen.count("#install:disabled"), 1);
    const label = makeFirmware("1.1.0", device.nextBuild);
    const refused = {
      "other.bin": makeFirmware("x", device.nextBuild),
      "start.bin": Buffer.from(label).fill(0xaa, 0, 1),
      "empty.bin": Buffer.alloc(0),
    };
    for (const [name, content] of Object.entries(refused)) {
      await screen.chooseFile(firmwareFile(`next-${name}`, label));
      await screen.untilText("#update-result", "Version 1.1.0. Running now: 1.0.0.");
      await screen.chooseFile(firmwareFile(name, content));
      await screen.untilText("#update-result", "not a Desk Clock firmware file");
      assert.equal(await screen.count("#install:disabled"), 1, name);
    }
    await screen.chooseFile(firmwareFile("same.bin", makeFirmware(device.version, device.build)));
    await screen.untilText("#update-result", "running now");
    assert.equal(await screen.count("#install:disabled"), 1, "the running version");
  });

  pageTest("firmware built by PlatformIO is recognised", {}, async (screen, device, t) => {
    const built = ["nodemcuv2", "ota"].map((name) => path.join(BUILD_FOLDER, name, "firmware.bin")).find(fs.existsSync);
    if (!built) return t.skip("run \"pio run\" first");
    await screen.openSettings();
    await screen.chooseFile(built);
    await screen.until(() => !document.querySelector("#install").disabled);
    assert.match(await screen.text("#update-result"), /^Version \d+\.\d+\.\d+\. Running now/);
  });

  const install = async (screen, device) => {
    await screen.openSettings();
    // About the speed of the real device, so that the progress can be seen.
    await screen.page.emulateNetworkConditions({ upload: 350000, download: 1000000, latency: 5 });
    const content = makeFirmware(device.nextVersion, device.nextBuild);
    await screen.chooseFile(firmwareFile(`${device.url.replace(/\D/g, "")}.bin`, content));
    await screen.until(() => !document.querySelector("#install").disabled);
    await screen.click("#install");
    return content;
  };

  pageTest("installing an update", {}, async (screen, device) => {
    const content = await install(screen, device);
    await screen.until(() => {
      const { value } = document.querySelector("#updating-progress");
      return value > 0.05 && value < 1;
    });
    await screen.fitsWidth();
    await screen.untilText("#updating-text", "restarts");
    assert.ok(device.received.includes(content), "the file arrives unchanged");
    assert.equal(await screen.count("#updating-progress[value]"), 0, "no percentage while waiting");
    await screen.see("#updating-done");
    assert.equal(await screen.text("#updating-title"), "Version 1.1.0 is installed");
    await screen.click("#updating-done");
    await screen.see("#view-login");
  });

  pageTest("an update that the device refuses", { update: "The file is damaged or incomplete. Build or download it again." }, async (screen, device) => {
    await install(screen, device);
    await screen.untilText("#update-result", "The file is damaged");
    await screen.see("#view-settings");
  });

  pageTest("an upload that is cut off", { update: "is cut off" }, async (screen, device) => {
    await install(screen, device);
    await screen.untilText("#update-result", "The connection was lost");
    await screen.see("#view-settings");
  });

  pageTest("an update after the sign-in has ended", {}, async (screen, device) => {
    await screen.openSettings();
    device.session = "";
    await screen.chooseFile(firmwareFile("expired.bin", makeFirmware(device.nextVersion, device.nextBuild)));
    await screen.until(() => !document.querySelector("#install").disabled);
    await screen.click("#install");
    await screen.see("#view-login");
    assert.equal(device.received.length, 0, "nothing is sent before signing in");
  });
});
