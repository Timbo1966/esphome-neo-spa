# ESPHome Waterway Neo Spa Controller

ESPHome integration for Waterway Neo 1500/2100 series hot tub controllers in Home Assistant.

Local Home Assistant integration and reverse-engineered RS-485 serial protocol documentation for **Waterway Neo 1500 and 2100 series** hot tub controllers, connecting an **ESP32** directly to the controller's onboard WiFi module port on JP18. Tested only on the Neo 1500 but believed to work on the 2100 as well.

> **SAFETY WARNING & DISCLAIMER:** Spa packs operate on **220V 60A power**, presenting a **serious risk of severe injury or death from electrocution**. **Always turn off power at the main circuit breaker** before opening the Waterway Neo controller enclosure or connecting/disconnecting any wiring. Additionally, improper wiring, voltage mismatches, or bus collisions on the RS-485 WiFi port can permanently damage or blow your controller board. Building, wiring, and using this integration is done entirely at your own risk.

## Features
- **100% Local Control:** No cloud needed. Works with the Waterway WiFi module still plugged in (if you make a Y-cable), or without it. Note: The WiFi module and app are terrible and support from Waterway is somewhere between poor and non-existent. The app does not even work on modern Android versions.
- **Non-Invasive Connection:** Plugs into the JP18 RS-485 WiFi header on the Waterway Neo mainboard without splicing topside keypad wires.
- **Protocol Decoder:** `neo_describe.h` writes every RS-485 frame to the log in plain English (e.g. "Turning light on", "Register Update: heat mode = Energy Saving").
- **Home Assistant Entities:**
  - Thermostat: water temperature and setpoint (two-way)
  - Switches: Light, Jet 1 (on = high speed), Jet 2 (Option output on the tested tub) NOTE: Some tubs may have different configurations.
  - Heat Mode select (Normal / Energy Saving / Vacation)
  - Serenity switch (turns off recirculation pump for a period of time)
  - Sensors: heating, at target, Recirculate Mode (Jet 1 low, run by the spa), priming, serenity, ozone, spa clock, filter cycles 1-4, No Heat Time, Silent Time, bus/connection diagnostics
  - Automatic spa clock sync after a power cut; status polling when no WiFi module is present
  - Home Assistant actions for filter cycles, No Heat / Silent Time and raw frames
  - Settings (setpoint, heat mode, schedules, units) re-read from the spa on a timer, so panel changes show up too

## Hardware & Wiring
- **Controller:** Waterway Neo 1500 (tested) / 2100 series mainboard, WiFi port JP18
- **Microcontroller:** M5Stack AtomS3 Lite (ESP32-S3)
- **Transceiver:** MAX3485 RS-485 board with an EN (DE + /RE) pin, 3.3 V

| Waterway WiFi Port (JP18) | RS-485 Module | ESP32 Pin | Notes |
| :--- | :--- | :--- | :--- |
| A | `A` | — | RS-485 pair |
| B | `B` | — | RS-485 pair |
| GND | `GND` | `GND` | Common ground between the spa bus and the ESP32 |
| — | `VCC` | `3V3` | Power the MAX3485 from the ESP32's 3.3 V, not 5 V |
| pin 4 (5 V) | — | `5V` | Powers the ESP32 from the spa. Never connect USB at the same time |
| — | `RO` (board label "TXD") | `GPIO6` | UART RX |
| — | `DI` (board label "RXD") | `GPIO7` | UART TX |
| — | `EN` (DE / RE) | `GPIO5` | Direction control, high while transmitting |

- Bus: 9600 baud, 8N1, ASCII frames.
- Use a transceiver whose direction pin is driven by the ESP32. **Auto-direction RS-485 boards (e.g. M5Stack RS485-ISO) receive fine but cannot transmit to this controller** — see [docs/neo-top-panel.md](docs/neo-top-panel.md).
- No bias resistors are needed with the ESP32 as the only device on JP18. If the Waterway WiFi module stays connected too (Y-cable), add 330 Ω bias (A → 3.3 V, B → GND). Details in [docs/neo-protocol.md](docs/neo-protocol.md) section 2.2.
- Turn the breaker off before connecting anything to JP18.

## Installation (ESPHome)
1. Clone this repository into your ESPHome configuration folder, so you have `<config>/esphome-neo-spa/`.
2. Create your own device file in the config folder, e.g. `<config>/hot-tub.yaml`. It holds only what is specific to your install and pulls in the rest:

   ```yaml
   substitutions:
     name: neo-hot-tub          # device name on your network
     friendly_name: Hot Tub     # prefix for the Home Assistant entities
     log_level: INFO            # DEBUG logs every raw frame

   packages:
     waterway_neo: !include esphome-neo-spa/esphome-neo-spa.yaml

   api:
     encryption:
       key: !secret hot_tub_api_key

   ota:
     - platform: esphome
       encryption: {}           # reuses the api key above

   wifi:
     ssid: !secret wifi_ssid
     password: !secret wifi_password
     ap: {}                     # fallback hotspot if WiFi fails
     # use_address: 192.168.1.50   # only if ESPHome can't find the board by name

   captive_portal:
   ```

   Most installs don't need `use_address`. It is for when ESPHome runs somewhere mDNS can't reach (another network, a cloud server, some Docker setups): give the board a fixed address on your router and put it here.
3. Anything in the `substitutions:` block at the top of `esphome-neo-spa.yaml` can be overridden the same way: pins (`rs485_tx`, `rs485_rx`, `rs485_en`), poll intervals, the Jet 2 key, the temperature range.
4. Compile and flash from the ESPHome Dashboard or CLI. To update later, `git pull` in `esphome-neo-spa/` and install again.

## Logging
The firmware has DEBUG compiled in and starts at the `log_level` you set (INFO by default).

- **INFO:** one line per frame, e.g. `RX: Status Update`, `RX: ACK`, `TX: Turning light on`. Routine polls and reads that the ESP32 sends are not shown.
- **DEBUG:** the raw frame, then a decoded line underneath:
  ```
  RX: $G0,0,00,00,00,10,67,00,!,AA,55
  Water 103.0F, target 104.0F, normal mode, heating no, at target no, Jet 1 off, Jet 2 off, light off, ozone off, filter cycle 0, f7 high bits 00
  ```

Change the level at run time with the **Log Level** select (under the device's configuration entities in Home Assistant); it goes back to `log_level` on restart. Logs are only streamed to whoever is watching (ESPHome dashboard, HA's device logs); Home Assistant does not store them.

## Current Progress
- ✅ Receive and decode all status frames and reverse-engineered all known top panel commands and WiFi app commands.
- ✅ All top panel controls and settings confirmed working on Neo 1500 except Demo Mode, Service Mode, and Panel Lock.
- ✅ Controls function during post-boot priming and with or without the WiFi module
- ✅ Serenity: Serenity mode requires a duration, and cannot be disabled prematurely. At the moment, it's a boolean switch for convenience. Turning it ON sets it to `serenity_minutes`, default 30, changeable in code; Turning OFF sets it to 1 minute, which ends it quickly.
- 🔄 Untested on Neo 2100 but believed to work since the 2100 is compatible with the same WiFi module on which this is based
- ❓ Ozone: Boolean switch. Controls optional Ozone generator in spa. I don't have one so it's untested but probably works.

## Protocol Documentation
See [`docs/neo-protocol.md`](docs/neo-protocol.md) for frame structures, controller broadcasts, read and write commands with expected replies, bit maps and registers. 
See [`docs/neo-top-panel.md`](docs/neo-top-panel.md) for earlier RJ45 top panel bus analysis. This is incomplete because I pivoted to the easier JP18 integration. Also, the top panel held the bus down when it wasn't transmitting. So sharing it with an ESP32 was impossible without disconnecting the top panel completely, or an ugly hack like using relays or some such to disconnect the top panel momentarily while the ESP transmits.
