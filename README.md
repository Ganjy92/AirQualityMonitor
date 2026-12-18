# AirMonitor — ESP8266 Air Quality Monitor

An indoor environmental monitoring station built on an **ESP8266 (ESP-12E / NodeMCU)**.
It reads air-quality sensors, computes derived comfort and risk indicators, keeps a 24-hour
history in RAM and serves everything through a **REST API** and a **web dashboard** hosted
directly on the device.

---

## Features

- **Live measurements**: temperature, relative humidity and pressure from a BME280 (or BMP280), TVOC and eCO₂ from an ENS160 + AHT21 module.
- **Gas sensor compensation**: the BME280 readings feed the ENS160 temperature/humidity compensation, with automatic fallback to the AHT21.
- **Derived metrics**: dew point, absolute humidity, plus comfort, ventilation, mold risk and condensation risk indicators.
- **Warnings**: plain-language advice when humidity, temperature, CO₂, PM2.5 or mold/condensation risk cross a threshold.
- **24 h history**: one averaged sample every 5 minutes (288 samples) in a ring buffer, with min/max/mean statistics.
- **Web dashboard**: responsive (Bootstrap 5), dark/light theme, metric cards, history charts (Chart.js) with 1/6/12/24 h ranges, device diagnostics. The comfort, ventilation and mold risk cards show the values and thresholds behind the indicator, with a hint on what to do. Cards can be rearranged by dragging them (touch: by the grip); the order is kept in the browser.
- **REST API** (`/api/v1/*`) returning JSON.
- **Remote sensors**: other devices on the local network can push their values with a generic JSON payload; they're shown on the dashboard next to the local sensors, marked as remote.
- **Wall surface sensors**: a remote value tagged `surfaceTemperature` (or `surfaceHumidity`) can be promoted, by drag and drop on the dashboard, to feed the mold and condensation risk with the conditions at the wall instead of the room air.
- **Two modes, chosen on the setup page**: connected to the home Wi-Fi (full dashboard), or standalone, with the device's own network and a simplified dashboard that needs no Internet.
- **First setup from the browser**: no credentials in the source code. On first boot the device opens the setup page (`http://airmonitor.local/login`), saves the settings and restarts; if the first connection fails within 30 s it goes back to the setup page. Holding the FLASH button for 5 s erases them.
- **Networking**: Wi-Fi station mode with auto-reconnect, a fallback access point when the network can't be reached, mDNS (`http://<hostname>.local`) and NTP time sync.
- **Fully non-blocking main loop**.
- **Pluggable sensors**: drivers implement a common `ISensor` interface, so adding hardware doesn't touch the application logic.
- **Mock sensor mode**: simulated data for every metric, for developing the dashboard without hardware.
- **Host unit tests** for the hardware-independent logic.

---

## Hardware

| Component | Notes |
|---|---|
| ESP8266 ESP-12E/F board (NodeMCU, Wemos D1 mini, …) | 4 MB flash |
| BME280 (or BMP280) | I²C @ `0x76` or `0x77`, auto-detected |
| ENS160 + AHT21 combo module | I²C, ENS160 @ `0x52`, AHT21 @ `0x38` |

**Wiring (I²C, 100 kHz)**

All sensors share the same I²C bus:

| Sensor pin | ESP8266 pin |
|---|---|
| SDA | D2 (GPIO4) |
| SCL | D1 (GPIO5) |
| VCC | 3V3 |
| GND | GND |

At boot the firmware scans the I²C bus and prints the devices it finds on the serial monitor (115200 baud), which helps with wiring checks.

### Gas sensor compensation

The ENS160 needs the ambient temperature and humidity to compute accurate TVOC/eCO₂ values.
Each cycle, the firmware writes them to the ENS160 compensation registers, choosing the source like this:

| Detected hardware | Temperature / humidity published | ENS160 compensation |
|---|---|---|
| BME280 | BME280 (T, RH, pressure) | BME280 |
| BMP280 (no humidity sensor) | T + pressure from BMP280, RH from AHT21 | T from BMP280, RH from AHT21 |
| No BME/BMP280 | AHT21 | AHT21 |

If the BME280 readings are older than 30 s (e.g. bus error), the ENS160 falls back to the AHT21 automatically.
The BME280 is read before the ENS160 in every cycle, so the compensation always uses the latest values.

---

## Project structure

```
include/              Shared headers
  AppConfig.h           All tunable parameters (intervals, history, thresholds)
  Secrets.example.h     Build-time secrets: access point password, NTP server (copy to Secrets.h)
  ISensor.h             Sensor driver interface
src/
  main.cpp              Wiring of the layers and non-blocking main loop
  domain/
    services/           API contract: the DTOs exchanged by each endpoint
    business/           IBusiness (one method per API) and its implementation,
                        business models (metrics, snapshot, warnings) and logic
                        (air quality, history/statistics, remote sensor registry)
  server/               HTTP transport (HttpServer) and JSON <-> DTO mapping (JsonMapper)
  sensors/              BME280/BMP280 and ENS160+AHT21 drivers, mock sensor, SensorManager
  network/              Wi-Fi, fallback access point, mDNS
  provisioning/         Credentials (validation, JSON, EEPROM store), setup page and
                        captive portal (SetupPortal), reset button
  platform/             ESP8266 implementation of IPlatform, logging, uptime
data/                 Web dashboard (uploaded to LittleFS)
test/test_native/     Unity unit tests run on the host
platformio.ini        Build environments (esp12e, native)
```

### Layers

| Layer (namespace) | Responsibility | Depends on |
|---|---|---|
| `domain::services` | DTOs: what each API receives and returns | nothing |
| `domain::business` | `IBusiness` (one method per endpoint), `Business`, business models and logic | `domain::services`, `IPlatform` |
| `server` | Routing, query/body/headers, API key, status codes, JSON ⇄ DTO | `IBusiness`, DTOs, ArduinoJson |
| `sensors`, `network`, `platform` | Hardware and OS | business models |
| `provisioning` | First setup, stored credentials, reset button | ArduinoJson, ESP8266 core |

The business layer has no Arduino or HTTP dependency: the hardware data (clock, heap, Wi-Fi)
comes through the `IPlatform` interface, so `Business` and `JsonMapper` are unit tested on the host.

To add an API: add its DTO in `domain/services`, a method in `IBusiness` and `Business`,
the JSON mapping in `JsonMapper` and the route in `HttpServer::begin()`.

---

## Getting started

### 1. Requirements

- [PlatformIO](https://platformio.org/) (VS Code extension or CLI)
- For the host tests only: a native `gcc`/`g++` in `PATH` (e.g. MSYS2/MinGW on Windows)

### 2. Build-time settings (optional)

The Wi-Fi credentials are **not** in the source code: they're entered on the setup page at first
boot (see [First setup](#first-setup)). Only two values are set at build time. To change them, copy the
template:

```bash
cp include/Secrets.example.h include/Secrets.h
```

| Constant | Purpose |
|---|---|
| `kApPassword` | Password of the `<hostname>-setup` access point (min. 8 characters, default `airmonitor`). **Change the default.** |
| `kNtpServer` | NTP server (default `pool.ntp.org`) |

`Secrets.h` is listed in `.gitignore`. If it's missing, the defaults of `Secrets.example.h` are used.
Constants from older versions (`kWifiSsid`, `kWifiPassword`, `kDeviceName`, `kHostname`,
`AIRMONITOR_REMOTE_API_KEY`) are ignored and can be deleted.

### 3. Build and flash

```bash
pio run -e esp12e                 # build firmware
pio run -e esp12e -t upload       # flash firmware
pio run -e esp12e -t uploadfs     # flash the dashboard (data/) to LittleFS
pio device monitor                # serial monitor (115200 baud)
```

> Upload the **filesystem image** as well. Without it the dashboard isn't served,
> but the REST API still works.

### 4. First setup

Without stored credentials (first boot, or after a reset) the device starts in **setup mode**:

1. Connect a phone or PC to the Wi-Fi network **`airmonitor-setup`** (password `kApPassword`,
   default `airmonitor`).
2. The setup page opens by itself (captive portal). Otherwise open
   **`http://airmonitor.local/login`** or `http://192.168.4.1/login`.
3. Choose the mode at the top of the page:
   - **Rete Wi-Fi di casa** (normal): the device joins your router — steps 4-5 below;
   - **Rete autonoma** (standalone): the device creates its own network — see
     [Standalone mode](#standalone-mode).
4. Tap your network in the list (strongest first, with signal and lock icons; **Aggiorna** scans
   again, hidden networks can be typed below the list), enter the password and, if you like, the
   device name. The hostname and the API key for remote sensors are under **Opzioni avanzate**
   (press the arrow).
5. Press **Salva e collega**. The device saves the credentials, restarts and joins your network.
   Reconnect the phone to your network and open `http://<hostname>.local`.

There is no connection test from the setup page: when the ESP8266 joins the router, its access
point moves to the router's channel and the phone drops off, so the result couldn't reach the page.
The first real connection decides instead:

- new credentials that never connected must succeed within **30 s** (`firstConnectTimeoutMs`), or
  at once fail on a wrong password: then the device goes back to the setup network by itself, and
  the page shows the reason with the values already filled in (type the Wi-Fi password again);
- once they have connected, the credentials are confirmed for good: if the router is off later
  (e.g. a power cut), the device keeps retrying and never falls back to the setup page.

The sensors keep measuring in setup mode, but the dashboard is available only after setup.
The device only uses 2.4 GHz networks.

#### Standalone mode

For use without a router (e.g. a cellar or a site without Wi-Fi). On the setup page choose
**Rete autonoma**, enter the name of the network the device will create (default: the device name)
and its password (8-63 characters, required), then **Salva e crea la rete**. The device restarts as
an access point only:

- connect the phone or PC to that network and open **`http://192.168.4.1`** (or
  `http://<hostname>.local`; any name typed in the browser leads to the device, its DNS answers
  every name with its own address);
- there is no Internet on that network, so the dashboard uses its **simplified graphics**: the
  basic styling of `app.css` instead of Bootstrap, no icons, and a simple built-in SVG chart
  instead of Chart.js;
- there is no NTP: the history shows the time since power-on (`+2h 15m`) instead of the clock time;
- remote sensors can join the same network and send to `http://192.168.4.1/api/v1/remote`
  (the ESP8266 access point accepts up to 4 clients at once).

The settings need no connection test and are kept until the next reset (FLASH button for 5 s),
which goes back to the setup page where either mode can be chosen.

#### Where the credentials are kept

As JSON in the ESP8266 **EEPROM sector**, a flash area separate from LittleFS: they survive both a
firmware upload and `uploadfs`, and the web server can't read them (the API never returns the
password). Only the reset button, or a full flash erase (`pio run -t erase`), removes them.

#### Reset the credentials

Hold the **FLASH** button (GPIO0, D3 on NodeMCU / Wemos D1 mini) for **5 seconds** while the device
is running. The credentials are erased, the on-board LED (GPIO2) **blinks 5 times** to confirm, and
the device restarts in setup mode as soon as you release the button. A shorter press does nothing:
the credentials stay as they are. The LED pin is `statusLedPin` in `AppConfig.h`.
The [promoted wall sensors](#wall-surface-promoted-sensors) are kept in their own EEPROM area and
are not erased by this reset.

- Don't hold FLASH while powering on or pressing RST: GPIO0 low at boot starts the flash bootloader.
- The RST button can't be used for this: while it's pressed the chip is held in reset and the
  firmware can't measure the press.
- To use another pin, wire a button between that pin and GND and set `resetButtonPin` in
  `AppConfig.h` (internal pull-up, pressed = LOW).

### 5. Open the dashboard

- On your network: `http://<hostname>.local` (mDNS) or the IP address printed on the serial monitor.
- If the configured network can't be reached within 30 s, the device starts the access point
  `<hostname>-setup` with the dashboard at `http://192.168.4.1` (not the setup page: the credentials
  change only through the reset button). The access point shuts down once the station connection comes back.

The dashboard loads Bootstrap, Bootstrap Icons and Chart.js from a CDN, so the **browser** needs
Internet access for full styling and charts. Without it (always the case in standalone mode) the page
still works, with basic styling and a simple built-in chart.

---

## Build options

Set these in `build_flags` in `platformio.ini`:

| Flag | Default | Effect |
|---|---|---|
| `USE_MOCK_SENSOR` | `0` | `1` = use simulated data for every metric instead of the real sensor |
| `USE_MDNS` | `1` | Advertise the device as `<hostname>.local` |
| `USE_NTP` | `1` | Sync the clock via NTP (timezone: Europe/Rome, with DST) |

When mock mode is on, the API reports `"simulated": true` and the dashboard shows a **SIMULATO** badge.

---

## Metrics

### Raw metrics

| Key | Unit | Provided by |
|---|---|---|
| `temperature` | °C | BME280/BMP280 (AHT21 if absent) |
| `humidity` | % RH | BME280 (AHT21 with a BMP280 or without BME) |
| `pressure` | hPa | BME280/BMP280 |
| `tvoc` | ppb | ENS160 |
| `eco2` | ppm (estimated) | ENS160 |
| `surfaceTemperature` | °C | A promoted remote sensor (see [Wall surface](#wall-surface-promoted-sensors)), or mock mode |
| `surfaceHumidity` | % RH | A promoted remote sensor (relative humidity measured at the wall) |
| `co2`, `pm25`, `illuminance`, `mq135` | various | Reserved for future sensors / mock mode |

Every value has a **status**: `valid`, `stale` (not updated for 3 sampling intervals) or `invalid`.

### Derived metrics

| Key | Description |
|---|---|
| `dewPoint` | Dew point (°C), Magnus formula |
| `absoluteHumidity` | Absolute humidity (g/m³) |
| `comfort` | Temperature comfort indicator |
| `ventilation` | CO₂-based ventilation indicator (needs a measured `co2` sensor) |
| `calculatedSurfaceHumidity` | Relative humidity at the wall (%), from the room air and `surfaceTemperature`; only while `surfaceHumidity` is missing |
| `moldRisk` | Humidity above threshold, tracked over time: at the wall when known, else the room air (see `moldRiskBasis`) |
| `condensationRisk` | Surface temperature vs. dew point (needs `surfaceTemperature`) |

Indicators use one scale: **0 = good, 1 = attention, 2 = bad**.

### Default thresholds (`AppConfig.h`)

| Parameter | Value |
|---|---|
| High / very high humidity | 70 % / 80 % RH |
| Low humidity | 30 % RH |
| Comfort temperature range | 18–26 °C (±2 °C tolerance = "attention") |
| Mold risk, room air | ≥ 70 % RH for ≥ 6 h |
| Mold risk, wall surface | ≥ 80 % RH at the surface for ≥ 6 h |
| Condensation margin | 2 °C above dew point |
| Ventilation (CO₂) | good < 800 ppm, poor ≥ 1000 ppm |
| PM2.5 | > 25 µg/m³ |

---

## REST API

All endpoints return JSON. All are `GET`, except where a method is shown. Responses aren't cached (`Cache-Control: no-store`).

| Endpoint | Description |
|---|---|
| `/api/v1/current` | Latest raw + derived metrics (value, unit, status) and active warnings |
| `/api/v1/history?hours=N` | Averaged samples over the last *N* hours (default/max 24), streamed |
| `/api/v1/statistics?hours=N` | Min / max / mean / count per metric over the window |
| `/api/v1/sensors` | Registered sensors: metrics, status, last error, interval, age of the last reading |
| `/api/v1/status` | Device diagnostics: Wi-Fi, IP, RSSI, uptime, free heap, free storage, NTP sync, firmware version |
| `/api/v1/config` | Device name, refresh/sampling intervals, history settings, thresholds |
| `/api/v1/remote` | Latest values of all remote devices (see [Remote sensors](#remote-sensors)) |
| `POST /api/v1/remote` | Push values from a remote device |
| `/api/v1/remote/promotions` | Promotable metrics and the remote device feeding each one |
| `POST /api/v1/remote/promotions` | Promote a device: `{"metric":"surfaceTemperature","device":"sonda-muro"}` |
| `DELETE /api/v1/remote/promotions?metric=` | Remove a promotion (back to the local value, if any) |

Example: `GET /api/v1/current`

```json
{
  "timestamp": 1765450000,
  "simulated": false,
  "moldRiskBasis": "room",
  "moldRiskDetail": { "humidity": 72.1, "threshold": 70, "hoursAbove": 1.5, "persistenceHours": 6 },
  "metrics": {
    "temperature": { "value": 21.4, "unit": "°C", "status": "valid" },
    "humidity":    { "value": 72.1, "unit": "%",  "status": "valid" },
    "dewPoint":    { "value": 16.2, "unit": "°C", "status": "valid" },
    "moldRisk":    { "value": 1,    "unit": "",   "status": "valid" }
  },
  "warnings": [
    { "code": "HIGH_HUMIDITY", "severity": "warning",
      "message": "Umidità elevata: si consiglia di arieggiare la stanza." }
  ]
}
```

`/api/v1/sensors` lists local and remote sensors together, each with `"remote": true` or `false`.

`moldRiskBasis` tells which humidity the mold risk uses: `surfaceMeasured` (promoted
`surfaceHumidity`), `surfaceCalculated` (from the promoted `surfaceTemperature`) or `room`.
`moldRiskDetail` gives the inputs of the indicator (`null` when it is not computed): the humidity
used (%), its threshold (%), the hours it has stayed continuously at/above the threshold, and the
hours after which the risk becomes critical. The dashboard shows them on the "Rischio muffa" card.

In setup mode only the setup API exists (used by the `/login` page):

| Endpoint | Description |
|---|---|
| `GET /api/v1/setup/info` | Form values: defaults, or those of the attempt that failed (never the Wi-Fi password) with `lastError` |
| `GET /api/v1/setup/networks[?refresh=1]` | Wi-Fi scan results; `{"scanning":true}` while the scan runs |
| `POST /api/v1/setup/save` | Body `{"ssid","password","hostname","deviceName","apiKey"}`: saves and restarts (`200`), `400` with `error` and `field` if a value is invalid |

Warning codes: `HIGH_HUMIDITY`, `LOW_HUMIDITY`, `TEMPERATURE`, `MOLD_RISK`, `VENTILATION`,
`CONDENSATION`, `PM25`. Warning messages and the dashboard are in Italian.

---

## Remote sensors

Any device on the local network (another ESP8266/ESP32, a Raspberry Pi, a script, …) can send its
readings to AirMonitor. Remote values are **generic**: the dashboard shows them as they are, as cards
next to the local sensors, with a dashed border and a **remoto · &lt;device&gt;** badge.
They aren't used for the history, statistics, derived metrics or warnings, unless they are
[promoted](#wall-surface-promoted-sensors).

### Payload

`POST /api/v1/remote` with `Content-Type: application/json`:

```json
{
  "device": "balcone",
  "interval": 60,
  "sensors": [
    { "name": "Temperatura", "value": 12.4, "unit": "°C" },
    { "name": "Umidità",     "value": 81,   "unit": "%" },
    { "name": "Luce",        "value": 3200, "unit": "lux" },
    { "name": "Muro",        "value": 14.1, "unit": "°C", "tag": "surfaceTemperature" }
  ]
}
```

| Field | Required | Rules |
|---|---|---|
| `device` | yes | Unique id of the sending device: 1–23 chars, letters, digits, `.` `_` `-` |
| `sensors` | yes | 1–8 items |
| `sensors[].name` | yes | 1–23 bytes |
| `sensors[].value` | yes | Number |
| `sensors[].unit` | yes | 0–11 bytes, `""` for dimensionless values |
| `sensors[].tag` | no | Metric key the value stands for (any key of [Raw metrics](#raw-metrics)); at most one value per tag |
| `interval` | no | Seconds between posts (default 60, range 1–3600) |

- Each post **replaces** all the values of that device, so always send the complete set.
- Values turn **stale** ("vecchio") after 3 × `interval` without posts.
- A silent device is removed after max(1 h, 6 × `interval`), freeing its slot.
- Up to **8 devices** at a time, the payload is at most 2 KB.

Responses: `200 {"ok":true,"device":"balcone","accepted":3}`, or `400` (invalid payload, with an
`error` message), `401` (wrong API key), `413` (too large), `507` (no free device slot).

Example with `curl`:

```bash
curl -X POST http://airmonitor.local/api/v1/remote \
  -H "Content-Type: application/json" \
  -d '{"device":"balcone","interval":60,"sensors":[{"name":"Temperatura","value":12.4,"unit":"°C"}]}'
```

### Wall surface (promoted sensors)

Mold grows where the air touching the wall is humid, and a cold wall makes it much more humid than
the room: 20 °C / 60 % air is about 87 % on a 14 °C wall. So a remote sensor on the wall can be
**promoted** to feed the local metrics:

| Tag | Feeds | Effect |
|---|---|---|
| `surfaceTemperature` | `surfaceTemperature` | Condensation risk; mold risk on the humidity at the wall, calculated (`calculatedSurfaceHumidity`) |
| `surfaceHumidity` | `surfaceHumidity` | Mold risk on the measured humidity at the wall (takes priority over the calculated one) |

1. The device sends the value with its `tag` (a device can send several tagged values, e.g. a
   temperature and humidity probe sends both tags, one per value).
2. On the dashboard, drag its card onto the matching slot of **Superficie del muro**, or use its
   **Usa come …** button (touch screens). Only values with a compatible tag can be dropped.
3. **Rimuovi** on the slot removes the promotion.

One device per metric. The promoted value then goes into the history, statistics, derived
metrics and warnings like a local reading. The promotion is by device id and saved in EEPROM:
it survives restarts and the credential reset. While the device is silent the metric is `stale`,
then `invalid`, and the mold risk falls back to the room air.

### Optional API key

By default any device on the LAN can post. To require a key, set **API key sensori remoti** under
**Opzioni avanzate** on the setup page (the **Genera** button creates a random one). To change it later,
reset the credentials and run the setup again.

Remote devices then send it in the `X-Api-Key` header. The traffic is plain HTTP, so the key only
keeps out devices that don't know it: it isn't protected from someone sniffing the local network.

---

## How it works

The main loop never blocks:

1. **Poll sensors**: each sensor is read at its own interval (5 s for the BME280, 10 s for the ENS160+AHT21).
2. **Build the API snapshot**: raw values, derived metrics and warnings, refreshed on new data or at least every second, so stale values get flagged.
3. **Record history**: readings are averaged and committed as one sample every 5 minutes, with a Unix timestamp when NTP is synced, otherwise uptime.
4. **Serve the network**: Wi-Fi/mDNS upkeep and HTTP requests.

### Adding a sensor

1. Implement `ISensor` (`name`, `initialize`, `readOnce`, `metrics`, `contribute`, `status`, `lastError`, `interval`).
2. Declare which metric keys it provides, e.g. `"pressure,pm25"`.
3. Register it in `setup()` with `registerSensor(...)`.

The API, history and dashboard pick up the new metrics automatically.

---

## Testing

The hardware-independent logic is covered by Unity tests run on the host: formulas, indicators, thresholds, invalid values, metric parsing, ring buffer, statistics, history aggregation, `millis()` rollover, the sensor manager with the air-quality service, and the provisioning logic (credential validation, JSON format, reset button long press).

```bash
pio test -e native
```

---

## Security notes

- Wi-Fi credentials are never in the source code: they're entered on the setup page and kept in the EEPROM sector, which the web server can't reach. New credentials are discarded back to the setup page if their first connection fails; once they have connected they are kept.
- The setup page exists only while no credentials are stored. In normal operation, including the fallback access point, there is no way to change the credentials over the network: only the reset button (held 5 s) erases them.
- Anyone with physical access to the device can reset it, or read the flash over USB: treat the device as trusted hardware.
- Change the access point password (`kApPassword`) before deploying: it protects the setup network too.
- The HTTP server has no authentication (except the optional key for remote posts) and uses plain HTTP. Use it only on trusted local networks.
- Remote values are displayed as text only, never as HTML, so a misbehaving device can't inject code into the dashboard.
- Credentials aren't persisted to flash by the Wi-Fi stack (`WiFi.persistent(false)`).
