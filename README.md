# ISyncDeskClock

ESP8266 firmware for a desk clock with an LED matrix, a battery-backed clock chip and an LED strip. It corrects its time over the
internet, and you set it up on a web page.

## Flash

    pio run -t upload          # build and flash over USB
    pio device monitor         # serial log, 115200 baud

Coming from the version that used WiFiManager? Run `pio run -t erase` first. It removes the old Wi-Fi password from the flash.

## First setup

1. Join the Wi-Fi network `DeskClock-XXXX` with a phone or laptop (the full name scrolls over the display). The setup page opens by
   itself; if not, open http://192.168.77.1.
2. Choose With Wi-Fi, your network and its password, and choose an admin password for the page.
3. The page shows the new address. From then on the clock is at http://desk-clock.local. After every start, its IP address scrolls past
   once.

Is there no Wi-Fi? See [Without Wi-Fi](#without-wi-fi). Otherwise, settings are saved only after the connection works. The setup hotspot is
open until this is done, so do it soon after flashing.

## Web page

- **Light, Brightness:** the display and the LED strip, each for day and night, and when the night starts and ends. Moving a slider shows
  the result on the clock for 5 seconds.
- **Light, LED strip:** the color, the effect (steady, breathe, color cycle, rainbow, scanner, candle, sparkle) and its speed. The clock
  shows your choice for 10 seconds, also while the strip is off. Bright colors such as white are limited to the power that warm white needs
  at 100%, so the power supply does not have to deliver more.
- Nothing is kept until you press Save.
- **Settings:** Wi-Fi, firmware version, state of the clock chip and the internet time, time zone, device name, admin password, software
  update, erase everything.

## Wi-Fi problems

| Situation | What to do or expect |
| --- | --- |
| Another Wi-Fi network | Settings, Change Wi-Fi. If the new network does not work, the clock returns to the old one. |
| Wi-Fi is gone, or the router starts slower than the clock | It keeps trying. After 2 minutes it also opens its hotspot, now protected by the admin password, so you can choose another network, or use it without Wi-Fi. |
| Admin password lost, or start again | Unplug the clock and plug it in again. Within 5 seconds, press the FLASH button on the board and hold it for 5 seconds. This erases all settings. |

The time never depends on Wi-Fi: the clock chip keeps it.

## Without Wi-Fi

Wi-Fi is optional. In the setup, choose Without Wi-Fi and an admin password. The time then comes from the phone, and the clock chip keeps
it, also without power. For a device that already uses Wi-Fi, the same choice is in Settings, Change Wi-Fi. It then forgets the network.

- The clock has its own Wi-Fi network `DeskClock-XXXX` all the time. The password is the admin password. Join it and open
  http://192.168.77.1 to change something. If the phone says that there is no internet, stay connected.
- The clock chip drifts by about a minute a year. To correct it, open Settings and press Use this phone's time.
- To use Wi-Fi after all, open Settings and press Connect to Wi-Fi.

## Update over Wi-Fi

First raise the version number in `src/firmware_updater.cpp`. Then either:

- From the terminal: `pio run -e ota -t upload`. It builds the firmware, asks for the admin password and installs it.
- From the web page: run `pio run`, then open Settings, Software update, and choose `.pio/build/nodemcuv2/firmware.bin`.

The display shows how much has arrived. Settings are kept. A wrong, damaged or interrupted file changes nothing. The ESP8266 does not keep
the old version, so firmware that is complete but does not work has to be replaced over USB. Versions before 1.4.0 can only be installed
over USB.

## Time

- The internet corrects the clock chip at every start and then every hour, if they differ by 5 seconds or more.
- A difference of 5 minutes or more is refused, because the internet can be wrong too. Settings then shows both times, and
  a button to use the internet time.
- If the chip has lost its time (empty battery), the display shows `--:--` until the internet has given it, or you have set it.
- Settings has the time zone, as the difference from UTC. It starts as UTC+7. Summer time is not automatic.

## Wiring

| Part | Pin |
| --- | --- |
| LED matrix (4 x MAX7219) DIN, CS, CLK | D7 (GPIO13), D4 (GPIO2), D5 (GPIO14) |
| Clock chip (DS3231) SDA, SCL | D2 (GPIO4), D1 (GPIO5) |
| LED strip (8 x WS2812) data | D3 (GPIO0), shared with the FLASH button |

## Security

Anyone who has the admin password can install firmware. The page uses plain HTTP, and passwords are stored unencrypted in flash. Do not
make the clock reachable from the internet.

## Code

| Path | Purpose |
| --- | --- |
| `src/main.cpp` | Starts everything, main loop, reset with the FLASH button |
| `src/connectivity.*` | Wi-Fi, setup and recovery hotspot, captive portal, mDNS |
| `src/request_server.*` | Collects web requests, so the web server never waits for one |
| `src/web_ui.*` | Web server, sign-in and JSON API, described in `docs/api.md` |
| `src/config_store.*` | Settings in flash (LittleFS) |
| `src/local_clock.*` | Time, from the clock chip and the internet |
| `src/lighting.*` | Chooses the brightness and the look of this moment, and previews |
| `src/display.*`, `src/led_strip.*` | LED matrix and LED strip |
| `src/firmware_updater.*` | Version number and updates over Wi-Fi |
| `src/pins.h` | Wiring |
| `lib/brightness/`, `lib/time_check/` | Rules for night and for time corrections, no Arduino code |
| `lib/firmware_image/` | Checks firmware files, no Arduino code |
| `lib/http_request/` | Tells when a web request is complete, no Arduino code |
| `lib/led_effects/` | Colors and effects of the LED strip, no Arduino code |
| `lib/Max72xxPanel/` | Copy of the library for the LED matrix |
| `include/ClockFontRD.h` | The big digits |
| `web/index.html` | The web page |
| `scripts/embed_page.py` | Compiles the web page and a build number into the firmware |
| `test/` | Unit tests for `lib/`, and browser tests for the web page in `test/web/` |
