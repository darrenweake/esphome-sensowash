# sensowash_serial — ESPHome external component

Controls a **Duravit SensoWash Starck F-Plus** (serial generation) shower-toilet over BLE from a cheap
ESP32-S3 board, exposing it to Home Assistant as native ESPHome entities. 

## Hardware

- Generic **ESP32-S3-DevKitC-1** (N8R2 or N16R8), USB-C
- No GPIO wiring required.

- I have used N16R8 so tweak the partition size if you use the 8MB variant.
- The bundled `config.yaml` enables **octal PSRAM** (N16R8 / N8R8) for the dashboard's Device Log.
  On an N8R2 board change it to `mode: quad`, or delete the `psram:` block. Without PSRAM everything
  else works; the Device Log is just disabled.

## Upgrading from v1.0

- **Flash over USB once.** v1.1 adds PSRAM and a core-dump partition, which change the bootloader
  config and partition table. An OTA update cannot apply those and silently rolls back to the old
  firmware. After this one USB flash, OTA works as before.
- **Run the web server stack fix** (see [below](#web-server-stack-fix)) before building.
- Have your pairing key in `secrets.yaml` before you flash. The partition change may wipe the copy
  saved in flash; with the key configured, the bridge re-pairs by itself.

## What's new in v1.1

- **Device Log** on the dashboard: the last 10,000 log lines, with search and level / source / time
  filters (needs PSRAM).
- **System Resources** card: RAM, flash app-slot usage and the flash partition map.
- **Descaling countdown** banner while a descale is running.
- Settings such as Night Light are polled, so the dashboard and Home Assistant show their real state.
- Bluetooth reconnects to the toilet automatically after a reboot.
- Plain-English Transmit / Receive logs, tagged by where each command came from.
- "Pairing Status" is a diagnostic entity, so Home Assistant accepts it.
- Fix for an occasional restart when the dashboard loads (see the stack fix below).

## Install

### Option A — pull it into your own ESPHome config (recommended)

This repo is laid out as a remote ESPHome external component. Add it to your device YAML and
ESPHome fetches it at compile time — no manual file copying:

```yaml
external_components:
  - source: github://darrenweake/esphome-sensowash@v1.1
    components: [sensowash_serial, web_dashboard]
    refresh: never      # pin the tag for reproducible builds
```

Then wire up the platforms (`sensowash_serial:`, plus the `button`/`switch`/`select`/`sensor`/
`binary_sensor`/`text_sensor` blocks and your `ble_client`). See [`config.yaml`](config.yaml) for a
complete working example you can copy from.

> Drop the `web_dashboard` entry from `components:` if you only want the Home Assistant entities
> and not the standalone tablet dashboard.

### Option B — clone and build the bundled config

Clone this repo and build the included [`config.yaml`](config.yaml) directly — it uses
`external_components: { source: { type: local, path: components } }`, so it compiles the component
straight from the checkout. Follow the step-by-step setup below.

## Layout

```
components/sensowash_serial/
├── __init__.py            # hub: schema, codegen, ble_client wiring, connect/disconnect triggers
├── sensowash_serial.{h,cpp}  # handshake state machine, frame build/parse, command queue, parsers
├── button/                # lid toggle, rear/lady wash, stop, nozzle clean, tank drain, descaling
├── switch/                # auto lid open/close, feedback tones, energy saving, comfort wash, holiday mode
├── select/                # night light, dryer, seat temp, water flow, nozzle position, wash water temp
├── sensor/                # descaling remaining (days), BLE signal strength
├── binary_sensor/         # seat occupied (occupancy)
└── text_sensor/           # serial no., SW/HW version, descaling state, fault codes, pairing status
components/web_dashboard/  # optional standalone dashboard served at "/"
patch_httpd_stack.py       # raises ESPHome's web server stack (see "Web server stack fix")
```

## Setup — step by step

### 1. Install ESPHome and add your secrets

```bash
pip install esphome
```

Copy `secrets.yaml.example` → `secrets.yaml` (it's git-ignored — your real values never get
committed) and fill in:

| key | what to put |
|---|---|
| `wifi_ssid` / `wifi_password` | your **2.4 GHz** Wi-Fi |
| `toilet_mac` | your toilet's BLE MAC — find it with a phone BLE scanner (nRF Connect, LightBlue) |
| `ota_password` | any password you choose; needed for future wireless updates |
| `handshake_key` | your toilet's 8-hex-char key **if you know it**. If you don't, leave it for now and follow step 4. |

### Web server stack fix

ESPHome's built-in web server runs with a small (~4 KB) task stack, and a full dashboard page load
can occasionally overflow it, which restarts the board. ESPHome has no setting for this, so
[`patch_httpd_stack.py`](patch_httpd_stack.py) raises it in your installed copy of ESPHome. Run it
with the same Python that runs ESPHome, **once after installing and again after every ESPHome
upgrade** (an upgrade undoes it), then do a clean build:

```bash
python patch_httpd_stack.py
esphome clean config.yaml
```

It is safe to run more than once. If you use the Home Assistant ESPHome add-on you can't patch it
this way; the dashboard still works, but may occasionally restart the board on page load. Builds
that leave out `web_dashboard` don't need the fix.

### 2. Flash the board (first time must be over USB)

Plug the ESP32-S3 into USB, then:

```bash
esphome run config.yaml --device COM3      # /dev/ttyUSB0 on Linux/Mac
```

`esphome run` flashes the board and then **streams its logs — keep that window open**, it's your
main feedback during pairing.

### 3. Open the dashboard

When the log shows the board has joined Wi-Fi, browse to **http://sensowash-bridge.local/**.
You'll see the control panel. The status bar at the bottom shows **"Bluetooth not linked"** — that's
expected until it pairs with the toilet.

### 4. Pair with the toilet

- **If you entered a `handshake_key` you already know:** there's nothing to do. Within a few seconds
  the status bar flips to **"Bluetooth linked"** and the Serial Number / Days-to-descale fields fill
  in. **Pairing done.**

- **If you DON'T know your key**, the toilet will only hand it over while it's in *pairing mode* —
  **There is no "pair" button on the dashboard**; you trigger
  it on the toilet itself:
  1. In `config.yaml`, **comment out** the `handshake_key: !secret handshake_key` line (so no key is
     set), and reflash. *(Don't set it to `00000000` — that's treated as a real key and skips pairing.)*
  2. With the dashboard open and showing **"Bluetooth not linked"**, **press the Bluetooth button on
     the toilet.**
  3. **Wait for the dashboard's status to change to "Bluetooth linked"** and the device info (Serial
     Number, Days to descale) to appear — **that's your success signal.** In the log window you'll
     also see `Learned handshake key XXXXXXXX` / `Persisted handshake key`.
  4. Copy that 8-character key into `secrets.yaml` as `handshake_key`, re-enable the `config.yaml`
     line, and reflash. This makes the pairing permanent (the auto-saved copy is lost if the flash is
     ever wiped).

### 5. Use it

Control everything from the dashboard, or add the board to Home Assistant — it appears automatically
over the ESPHome API. From now on you can update it wirelessly with `esphome run config.yaml`
(it uses the `ota_password` from your secrets).

> You can point the ESPHome dashboard / HA add-on at this folder as a local external component
> instead of using the CLI.

## Handshake key — how it works

Pairing (above) revolves around a 4-byte key (8 hex chars). The technical details:

- The key is **deterministic per toilet** and never changes once learned.
- **Key configured** (`handshake_key` in `secrets.yaml`): on connect the bridge writes it directly
  and is ready in well under a second.
- **Key absent** (line commented out): the bridge writes a `00000000` challenge and waits. The
  toilet only discloses its real key once you put it in pairing mode (its Bluetooth button); the
  firmware then logs `Learned handshake key …` and **persists it to the ESP's flash (NVS)**, so
  later boots skip the wait. Setting the key to `00000000` does **not** enrol — it's treated as a
  (wrong) real key.
- The learned key is kept in NVS flash and **survives OTA updates** (it is not cleared by
  `esphome clean`, which only wipes the local build folder). To clear it deliberately, use the
  forget endpoint below. Keep the learned value in `secrets.yaml` for a permanent record.
- ⚠️ There is **no UI prompt** for any of this — watch the dashboard's Bluetooth status and/or the
  ESPHome logs (see Setup step 4).

## Forgetting / re-pairing the toilet (de-pair)

To make the bridge **forget its stored key and pair again from scratch** — e.g. moving it to a
different toilet, or recovering from a wrong key — there is a hidden, REST-only endpoint. It is
deliberately **not exposed to Home Assistant or the dashboard UI**, so it can't be triggered by
accident:

```bash
curl -X POST -H "Content-Length: 0" \
  "http://sensowash-bridge.local/button/Forget%20Pairing%20Key/press"
```

(The `-H "Content-Length: 0"` header is required — the board returns `411` without it. Use your
board's IP instead of `sensowash-bridge.local` if mDNS isn't available.)

This wipes the stored key from flash and reboots. On the next connect the bridge writes the
`00000000` challenge and waits — **press the Bluetooth button on the toilet** to re-enroll, exactly
like first-time pairing (see [Pair with the toilet](#4-pair-with-the-toilet) above). You'll see
`Learned handshake key …` → `Persisted handshake key` → `Handshake complete` in the logs.

> If you also have a `handshake_key` set in `secrets.yaml`/`config.yaml`, comment it out before
> forgetting — otherwise the bridge will just re-apply the configured key on reboot instead of
> enrolling.

## Entities

Every entity is optional: add only the keys you want under each platform (see
[`config.yaml`](config.yaml) for all of them).

| Platform | Key | Entity | Opcode / source |
|---|---|---|---|
| button | `lid_toggle` | Lid Toggle | `0x09` |
| button | `rear_wash` / `lady_wash` | Rear Wash / Lady Wash | `0x02` / `0x03` + current wash settings (see note) |
| button | `wash_stop` | Stop Wash | `0x01` |
| button | `nozzle_self_clean` / `nozzle_manual_clean` | Nozzle Self-Clean / Manual Clean | `0x60` / `0x61` |
| button | `tank_drain_en1717` | Tank Drain (EN1717) | `0x62 [00]` |
| button | `descaling` | Start Descaling | `0x63` (also starts the dashboard countdown) |
| switch | `auto_lid_open` / `auto_lid_close` | Auto Lid Open / Close | `0x43` / `0x44`, state from func config byte0 bit6 / bit7 |
| switch | `beep` | Feedback Tones | `0x40`, state from func config byte0 bit0 |
| switch | `energy_saving` | Energy Saving | `0x47`, optimistic tracking (see note) |
| switch | `comfort_wash` | Comfort (oscillating) Wash | `0x20 [0/1]`, state from func config byte1 bits2-3 |
| switch | `holiday_mode` | Holiday Mode | ON sends `0x62 [01]` (drains the tank), optimistic (see note) |
| select | `night_light` | Night Light (Off/On/Auto) | `0x41 [0/1/2]`, state from func config byte0 bits2-3 |
| select | `dryer` | Dryer (Off/Low/Warm/Hot) | Off→`0x01`, else `0x04 [1/2/3]` |
| select | `seat_temperature` | Seat Temperature (Off/Low/Warm/Hot) | `0x25 [0-3]`, state from func config byte2 bits4-5 |
| select | `water_flow` | Water Flow (Low/Medium/High) | `0x22 [0-2]` |
| select | `nozzle_position` | Nozzle Position (1-5) | `0x21 [0-4]` |
| select | `wash_water_temperature` | Wash Water Temp (Off/Low/Medium/High) | `0x23 [0-3]` |
| sensor | `descaling_remaining` | Descaling Remaining (d) | `0x69` request → `0x66` response (2-byte BE) |
| sensor | `ble_rssi` | BLE Signal (dBm, diagnostic) | read from the BLE link every 10 s |
| binary_sensor | `seat_occupied` | Seat Occupied (occupancy) | toilet state `0x53` byte0 bit2 |
| text_sensor | `serial_number` / `software_version` / `hardware_version` | Serial / SW ver / HW ver | `0x59` / `0x57` / `0x5B` |
| text_sensor | `descaling_state` / `fault_codes` | Descaling State / Fault Codes | `0x65` / `0x55` |
| text_sensor | `pairing_status` | Pairing Status (diagnostic) | bridge state: `offline` / `connecting` / `awaiting_key` / `paired` |

Function config (`0x51`), toilet state (`0x53`) and descaling state (`0x65`) are polled every
30 s while connected, so settings changed on the toilet itself show up in the dashboard and Home
Assistant.

### Notes

- **Energy Saving** is tracked optimistically: writing it ON with no schedule entries makes the
  next `0x51` readback report OFF, so the firmware trusts the local state after sending the
  command (seeded once from byte3 on first connect).
- **Dryer** has speed control in this protocol —  speed 1,2,3 + stop.
- **Rear / Lady Wash** send the current Water Flow, Nozzle Position, Wash Water Temp and Comfort
  Wash settings with the start command, so set those selects first.
- **Holiday Mode** is tracked optimistically: the toilet never reports it, so the switch turns
  itself off again the next time the seat is used.
- **Hardware Version** is not always answered by this toilet's firmware; the entity stays unknown
  if no response arrives.
- All command writes are write-without-response, paced ~130 ms apart through an outbound queue.

## Protocol summary

Frame: `[0x55][0x05][len][opcode][payload...][checksum]`, `len = payload+3`,
`checksum = (len + opcode + Σpayload) & 0xFF`. Golden values: stop `55 05 03 01 04`,
eco flush `55 05 03 0C 0F`, full flush `55 05 03 0B 0E`.
