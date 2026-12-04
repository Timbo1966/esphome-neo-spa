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
  - Switches: Light, Jet 1 (on = high speed), Jet 2, Serenity (turns off the recirculation pump for a period of time: on = `serenity_minutes`, 30 by default; off ends it within a minute). NOTE: Some tubs may have different configurations; see `jet2_key`.
  - Selects: Heat Mode (Normal / Energy Saving / Vacation), Temperature Units
  - Schedules you can set: Filter Cycle 1-4, No Heat Time and Silent Time, each as a start time and a length
  - Sensors: Water Temperature, Target Temperature, Active Filter Cycle, Heater (Off / Low / High: the heater starts on Low, 110 V, and goes to High, 220 V, after about 4.5 minutes; the panel shows one and three bars), Heating (on for Low or High), At Target Temperature, Recirculate Mode (Jet 1 low, run by the spa), Serenity Mode, Priming, Ozone, No Heat Time Active, Silent Time Active (on while that schedule is running)
  - Diagnostics: Bus Active, Last Command Acked, Config Loaded, WiFi Module Present, Last Spa Boot, Spa Counter 0x43, Last ESP32 Boot, Corrupt Frames, Unknown Messages, WiFi Signal, IP Address, and the panel's Clock Format
  - Configuration: Enable Hot Tub Control (off = listen only, nothing is ever sent), Language (English / Spanish / French / German / Norwegian / Italian), Panel Lock (Off / Panel / Temp / Menu; only one at a time. If Menu lock is on, the only ways out are this select or power-cycling the spa and opening the menu during priming), Log Level, Rotate Display, Status Polling, Auto Clock Sync After Reboot, Sync Spa Clock button
  - If the spa stops answering for 30 s, Bus Active turns off and the spa's values show as unknown until it answers again
  - Automatic spa clock sync after a power cut, and hourly if it drifts; status polling when no WiFi module is present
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
- Use a transceiver whose direction pin is driven by the ESP32. **Auto-direction RS-485 boards (e.g. M5Stack RS485-ISO) receive fine but cannot transmit to this controller** — see [docs/neo-top-panel.md](docs/neo-top-panel.md) and [docs/rs485-auto-direction.md](docs/rs485-auto-direction.md) (work in progress).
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

- **INFO:** only what changed, e.g. `RX: Status update: Temp changed to 103.0F, heater low`, `RX: Register Update: heat mode = Vacation`, `TX: Turning light on`. Status frames that change nothing, and the ESP32's own routine polls and their replies, are not shown. All lines use the tag `spa`.
- **DEBUG:** every frame on one line, raw frame then decoded text, plus what changed for status frames:
  ```
  RX: $G0,0,00,01,00,10,67,00,!,AA,55 | Water:103.0F, Target:104.0F, Heat mode:normal, Heater:off, At target:no, Jet1:low, Jet2:off, Light:off, Ozone:off, Filter cycle:none, Serenity:no, Priming:no (Temp changed to 103.0F)
  ```

Change the level at run time with the **Log Level** select (under the device's configuration entities in Home Assistant); it goes back to `log_level` on restart. Logs are only streamed to whoever is watching (ESPHome dashboard, HA's device logs); Home Assistant does not store them.

## Current Progress
- ✅ Receive and decode all status frames and reverse-engineered all known top panel commands and WiFi app commands.
- ✅ All top panel controls and settings confirmed working on Neo 1500 except Demo Mode, Service Mode and Special Temp.
- ✅ Panel Lock (Panel / Temp / Menu) and Language: read and set from Home Assistant, and panel changes show up too. Locks only affect the panel; Home Assistant controls keep working.
- ✅ Heater stages: the status frame shows Low (start-up, 110 V) and High (full power, 220 V) separately; confirmed with a meter.
- 🔄 Special Temp (one-time 105/106 °F boost): panel only. It sends nothing on the bus and isn't in any readable register.
- ✅ Controls function during post-boot priming and with or without the WiFi module
- ✅ Serenity: Serenity mode requires a duration, and cannot be disabled prematurely. At the moment, it's a boolean switch for convenience. Turning it ON sets it to `serenity_minutes`, default 30, changeable in code; Turning OFF sets it to 1 minute, which ends it quickly.
- 🔄 Untested on Neo 2100 but believed to work since the 2100 is compatible with the same WiFi module on which this is based
- ✅ Ozone: sensor only. The spa runs its optional ozone generator on its own schedule; there is no ozone command.

## Protocol Documentation
See [`docs/neo-protocol.md`](docs/neo-protocol.md) for frame structures, controller broadcasts, read and write commands with expected replies, bit maps and registers. 
See [`docs/neo-top-panel.md`](docs/neo-top-panel.md) for earlier RJ45 top panel Y-cable bus analysis. This path was abandoned because it was not possible to transmit with the top panel connected.
