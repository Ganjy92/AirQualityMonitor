# Changelog

All notable changes to AirMonitor. Details on each feature are in the [README](README.md).

## [Unreleased] — branch `feature/surfaceSensorRoles`

### Wall surface sensors (promotion of remote sensors)

- **Metric tags in the remote payload**: each value of `POST /api/v1/remote` can carry an optional
  `"tag"`, the key of the metric it stands for (e.g. `surfaceTemperature`). Unknown tags, or the same
  tag on two values of one payload, are refused with `400`. A device can send several tagged values.
  `GET /api/v1/remote` returns the tag of each value.
- **Promotion**: a remote device can be promoted to feed a wall metric, one device per metric:
  - `GET /api/v1/remote/promotions`: promotable metrics, promoted device, live value and status;
  - `POST /api/v1/remote/promotions` `{"metric","device"}`: `404` unknown device, `409` the device
    sends no value with that tag, `500` save failed;
  - `DELETE /api/v1/remote/promotions?metric=`: removes the promotion.
  The promoted value is used like a local reading (snapshot, history, statistics, derived metrics,
  warnings). While the device is silent the metric turns `stale`, then `invalid`.
- **Persistence**: promotions are saved in EEPROM, survive restarts, and are **not** erased by the
  credential reset.
- **Dashboard**: new "Superficie del muro" panel with one drop slot per wall metric. Remote cards with
  a compatible tag can be dragged onto their slot, or promoted with the "Usa come …" button (touch
  screens). Tag badges on remote cards, "Rimuovi" on each slot, and a line explaining which humidity
  the mold risk is based on.
- **Mold risk detail**: `GET /api/v1/current` returns `moldRiskDetail` (humidity used, threshold,
  hours above it, persistence hours). The "Rischio muffa" card shows them as two bars (humidity vs
  threshold, time above vs persistence) with a one-line explanation.
- **Comfort and ventilation detail**: the "Comfort" card shows temperature against the comfort range
  and humidity against its ideal range, the "Ventilazione" card CO2 against the good/poor limits, each
  with a hint on what to do. Computed in the browser from `GET /api/v1/config`, which now also
  returns `thresholds.lowHumidity`.
- **Custom card order**: the overview cards (local and remote) can be dragged to another position
  (mouse: the whole card; touch: the grip). The order is saved in the browser (`localStorage`), not
  on the device; "Ripristina ordine" goes back to the default.
- **Dashboard on phones**: tag and device badges on remote cards wrap onto more lines instead of
  being cut.

### Mold and condensation risk

- New metrics: `surfaceHumidity` (measured at the wall, % RH) and the derived
  `calculatedSurfaceHumidity` (from room temperature/humidity and the wall temperature, Magnus formula,
  only while `surfaceHumidity` is missing).
- The mold risk uses the best available humidity: measured at the wall, then calculated at the wall
  (threshold `moldSurfaceHumidity`, 80 %), otherwise the room air (threshold `moldHumidity`, 70 %).
  The 6 h persistence timer restarts when the basis changes. The `MOLD_RISK` warning says when it
  refers to the wall surface.
- `/api/v1/current` reports the basis in `moldRiskBasis`: `room`, `surfaceCalculated` or
  `surfaceMeasured`. `/api/v1/config` includes `moldSurfaceHumidity`.

### Changed

- **Renamed** the metric `surfaceTemp` to `surfaceTemperature` (API keys, history, dashboard).
  Clients reading `surfaceTemp` must be updated.
- EEPROM layout shared by all stores (`platform/EepromLayout.h`, 2 KB): credentials at 0–1023,
  promotions at 1024–1279. Every store calls `EEPROM.begin()` with the same total size, so a save of
  one never erases the other. Credentials saved by previous versions are still read.
- History/statistics DTOs sized for 12 metrics. RAM use grows by about 2.5 KB (71.6 % at build time).

### Notes

- After updating, upload both the firmware and the filesystem image (`uploadfs`): the dashboard
  changed.

## 2026-12-16 — First setup from the browser

- **No credentials in the source code**: on first boot (or without valid credentials) the device
  opens the setup page at `http://airmonitor.local/login`, with Wi-Fi SSID/password, hostname, device
  name and optional remote API key.
- Credentials stored as JSON in the EEPROM sector (magic + length + CRC32): they survive firmware and
  filesystem uploads, and the API never returns the password.
- **Reset**: hold the FLASH button (GPIO0) for 5 s; the on-board LED blinks 5 times to confirm, then
  the device restarts in setup mode.
- Setup page: list of visible Wi-Fi networks (scan with refresh), advanced options (hostname, API key)
  behind an arrow toggle.
- **No connection test before saving**: the new credentials are saved as *pending*; if the first
  connection does not succeed within 30 s the device returns to the setup page, with the previous
  values pre-filled and the error shown.

## 2026-12-15 — Remote sensors and layered architecture

- `POST /api/v1/remote`: devices on the local network push generic values (name, value, unit), shown
  as remote cards on the dashboard; optional `X-Api-Key`; stale/purge handling, up to 8 devices.
- Code split into layers: business logic behind `IBusiness`, DTOs, JSON mapper, HTTP transport only.

## 2026-12-14 — Gas sensor compensation

- The ENS160 is compensated with the BME280 temperature/humidity, with fallback to the AHT21.

## 2026-12-10 / 2026-12-11 — Unified sensors and README

- Common sensor interface for BME280/BMP280 and ENS160 + AHT21, project README.

## 2026-11-27 — First version

- ESP8266 environmental monitor: live metrics, derived indicators, 24 h history, web dashboard,
  REST API.
