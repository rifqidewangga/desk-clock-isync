# API

The web page uses this API too. Send and receive JSON. Errors look like `{"error": "text for the user"}`.

**Signing in:** HTTP Basic with the user name `admin` and the admin password, or the cookie from `POST /api/login`. After 5 wrong passwords
in a row, every password is refused for 30 seconds. No sign-in is needed before the first setup, or on the hotspot after it, which has the
admin password as its Wi-Fi password.

| Request | Sign-in | Purpose |
| --- | --- | --- |
| `GET /api/state` | no | `mode` (`setup`, `online`, `recovery`, or `offline`: used without Wi-Fi), `authorized`, `hostname`, `device`, `version`, `build`. Signed in also `ssid`, `ip`, `rssi`, `uptime` (seconds), `time`, `clockChip` (`ok`, `not set`, `not found`), `timeSync` (`none`, `done`, `refused`), `syncedAt`, `internetTime` while it is refused, `utcOffset` |
| `POST /api/login` | no | `{"password"}`, sets the cookie |
| `POST /api/logout` | no | Ends this session |
| `GET /api/brightness` | yes | The brightness, see below, with `now` (`day` or `night`) and `time` |
| `POST /api/brightness` | yes | Saves the brightness. What is left out stays the same |
| `POST /api/brightness/preview` | yes | `{"display", "strip"}`, shown for 5 seconds and not saved |
| `GET /api/strip` | yes | The look of the LED strip, see below |
| `POST /api/strip` | yes | Saves the look. What is left out stays the same |
| `POST /api/strip/preview` | yes | The same fields, shown for 10 seconds and not saved. Also lights a strip that is off |
| `GET /api/networks` | yes | `scanning`, and `networks` with `ssid`, `rssi`, `security` (`open`, `password`) |
| `POST /api/networks/scan` | yes | Starts a new scan |
| `POST /api/join` | yes | `{"ssid", "password", "adminPassword"}`. Saved only if it works. The admin password is only used in the first setup |
| `POST /api/offline` | yes | Use without Wi-Fi: `{"adminPassword", "utc"}`. Forgets the network and keeps the hotspot on. The admin password is only used in the first setup, and `utc` can be left out. Answers like `POST /api/time` |
| `GET /api/join` | no | `state` (`idle`, `connecting`, `connected`, `failed`), and `error` or `ip` and `hostname` |
| `POST /api/time` | yes | `{"utc"}`, sets the clock to this time, in seconds since 1970 (`date +%s`), for places without internet. Answers with the new `time`, and `kept`: false if the clock chip does not work, so the time is lost at the next restart |
| `POST /api/internet-time` | yes | Sets the clock to the refused `internetTime`. Error 409 if there is none |
| `POST /api/settings` | yes | `{"hostname"}`, `{"utcOffset"}`, or `{"currentPassword", "newPassword"}` for the admin password |
| `POST /api/update` | yes | Installs a firmware file, sent as a form (`multipart/form-data`), and restarts. The clock stands still while it arrives |
| `POST /api/factory-reset` | yes | Erases all settings and restarts |

Moments such as `time` are local time, for example `2026-12-26T18:00:00`. They are left out while they are not known.
`utcOffset` is the time zone in minutes ahead of UTC, from -720 to 840 in steps of 15. UTC+7 is 420.

## Brightness

    {"day": {"display": 6, "strip": 0}, "night": {"display": 1, "strip": 100}, "nightFrom": 18, "nightTo": 6}

- `display`: 0 (off) to 16. `strip`: 0 (off) to 100 percent.
- `nightFrom`, `nightTo`: full hours, 0 to 23. The same hour twice means there is no night.

## LED strip

    {"effect": "steady", "color": "#ffc946", "speed": 5}

- `effect`: `steady`, `breathe`, `cycle`, `rainbow`, `scanner`, `candle` or `sparkle`.
- `color`: as on a screen. How dark it is does not matter, because the brightness is set above. `cycle` and `rainbow` do not use it.
- `speed`: 1 to 10. `steady` does not use it.

## Example

`curl` asks for the password, so it does not end up in the shell history:

    curl -u admin -H "Content-Type: application/json" -d '{"night":{"strip":20}}' http://desk-clock.local/api/brightness
    curl -u admin -H "Expect:" -F "firmware=@.pio/build/nodemcuv2/firmware.bin" http://desk-clock.local/api/update
