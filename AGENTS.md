# Desk Clock: notes for developers and coding agents

Read `README.md` first: it has the features, the wiring and a map of the code. This file holds what is not obvious from the code.

`src/connectivity.*`, `src/firmware_updater.*`, `lib/firmware_image`, sign-in in `src/web_ui.cpp`, most of `web/index.html` and the browser
tests come from `../fish-feeder`. `src/request_server.*` and `lib/http_request` are the same files in both. A bug found in one is probably
in the other too. `connectivity.*` differs only in the hotspot name: keep it that way, so the two can be compared.

## Build and test

| What | Command |
| --- | --- |
| Firmware | `pio run` (before the tests, because they also check this file) |
| Unit tests | `test/run_in_docker.sh`, or `pio test -e native` with `g++` on the PC |
| Web page | `cd test/web && npm ci && npm test` (Node 22 or later, Google Chrome) |
| Which firmware is running | `curl http://desk-clock.local/api/state`, works without signing in |

- `build` in that answer and in the serial log changes with every change of the source code. Compare it to be sure that the new firmware runs.
- When the API in `src/web_ui.cpp` changes, change `test/web/fake_device.js` and `docs/api.md` too.
- For a release, raise `FW_VERSION` in `src/firmware_updater.cpp`.
- A build and these tests do not prove that Wi-Fi, an update, the display or the LED strip works. Say which of these was tried on the real
  clock.

## Before flashing

The fish feeder has the same kind of board and also appears as `/dev/ttyUSB0`. Check the chip ID with `esptool.py chip_id`: the clock's
ends in `BA77`, the feeder's in `C062`. `pio run -t upload` keeps the settings, `pio run -t erase` removes them.

There is no way back after a bad update over Wi-Fi, except USB. Try a new version on USB first if you can.

## Rules

- **Never wait in `setup()` or `loop()`**, not for Wi-Fi, an answer from the internet, or a scrolling text. Everything shares one loop, so
  waiting stops the clock and the web page. WiFiManager and NTPClient were removed for this reason: do not bring them back.
- Never leave the radio in access point mode only. The first version did when the router was slow to start, and stayed offline until a
  restart. Without Wi-Fi (`Settings::offline`) the hotspot stays on and no network is tried, but the mode is the same.
- Wi-Fi is optional: everything has to work in the mode `offline` too, and the page must not need the internet.
- The hotspot has the admin password. When that changes, call `Connectivity::restartHotspot()`.
- The clock chip always holds UTC+7, whatever time zone the user has chosen. Changing that makes every clock 7 hours wrong, until its user
  presses "Use internet time". Outside `src/local_clock.cpp`, every time is local time in the chosen zone.
- Use `local_clock`, not RTClib directly. RTClib returns a random time if the chip does not answer.
- Do not use `pool.ntp.org`: on the network of this clock its answers were empty. An empty answer looks like 2036-02-07.
- D3 (GPIO0) is the LED strip and the FLASH button. The button can only be read before `LedStrip::begin()`, and the clock does not start
  if this pin is low while it is switched on.
- `lib/led_effects` gives the exact values for the LEDs. Do not use FastLED's brightness, correction or temperature: they round dim colors
  down, and warm white became red. Keep the power limit in `render()` too: white at 100% would need almost twice the current of warm white.
- A new effect needs its name in `lib/led_effects`, in `EFFECTS` in `web/index.html` and in `docs/api.md`.
- The label `@DESKCLOCK-FW|version|build|` in the firmware is how a file is recognised. `src/firmware_updater.cpp`, `lib/firmware_image` and
  `web/index.html` must agree on it.
- `ESP8266WebServer` waits for the rest of a request, and nothing else runs meanwhile. `src/request_server.*` therefore collects requests
  first: do not go back to the plain `ESP8266WebServer`. Only files are read while they arrive. Keep the check for a stalled one in
  `WebUi::begin()`: without it, an upload that is cut off stops the clock until it is unplugged.
- Do not change `board_build.ldscript`: the settings would be erased.
- Never ask for the admin or Wi-Fi password in a chat, and never put one in a file or on a command line. A backup of the flash contains
  both, so never commit one.
