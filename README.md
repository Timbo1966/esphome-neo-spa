# ESPHome Waterway Neo Spa Controller

ESPHome integration for Waterway Neo 1500/2100 series hot tub controllers in Home Assistant.

Local Home Assistant integration and reverse-engineered RS-485 serial protocol documentation for **Waterway Neo 1500 and 2100 series** hot tub controllers, connecting an **ESP32** directly to the controller's onboard WiFi module port on JP18. Tested only on the Neo 1500 but believed to work on the 2100 as well.

> **SAFETY WARNING & DISCLAIMER:** Spa packs operate on **220V 60A power**, presenting a **serious risk of severe injury or death from electrocution**. **Always turn off power at the main circuit breaker** before opening the Waterway Neo controller enclosure or connecting/disconnecting any wiring. Additionally, improper wiring, voltage mismatches, or bus collisions on the RS-485 WiFi port can permanently damage or blow your controller board. Building, wiring, and using this integration is done entirely at your own risk.

## Features
- **100% local control:** No cloud. Works with the Waterway WiFi module still plugged in (with a Y-cable) or without it. The module and app are poor, and the app does not run on modern Android.
- **Non-invasive connection:** Plugs into the JP18 RS-485 WiFi header on the mainboard; no splicing of the top panel wires.
- **Thermostat:** A Home Assistant climate entity for water temperature and setpoint (two-way), with the heat modes as presets: **Normal**, **Economy** (the panel calls it Energy Saving) and **Vacation**. It works with the stock thermostat card, including the "Climate preset modes" dropdown. It shows only what the spa reports, so a change appears once the spa confirms it. The card shows "heating" only while the spa's heater bit is set (`$G0` field 5 bit 7 low, field 7 bit 7 high), otherwise "idle". The spa has no heater off: Off is listed, but choosing it does nothing. Needs ESPHome 2026.9 or newer (template climate).
- **Jets, light, Serenity:** Switches for Light, Jet 1 (on = high speed), Jet 2 and Serenity (on = `serenity_minutes`, 30 by default; some tubs need a different `jet2_key`).
- **Pipe freeze protection (optional):** with a temperature sensor on the spa's pipes, the ESP32 starts recirculation (Jet 1 low) when the pipes drop below a trigger (50 F), even in Silent Time. **It depends on Home Assistant:** the pipe temperature comes from there, so if Home Assistant, WiFi or the sensor is down there is **no protection** (only a warning in the log). It does not notice a sensor stuck on its last value, cannot help if the power is out or the spa is not answering, raises no alarm, and has not yet been proven in a real freeze. Do not rely on it as your only freeze protection. See "Pipe freeze protection".
- **Schedules and settings:** Filter Cycles 1-4, No Heat Time and Silent Time (start time and length), Heat Mode (Normal / Economy / Vacation), Temperature Units, Language, Panel Lock (Off / Panel / Temp / Menu) and Rotate Display, set from HA. Panel changes show up too, because settings are re-read every 10 minutes (setpoint, heat mode and units are announced by the spa at once; schedule changes made on the panel appear at the next re-read). See "Periodic settings check" in `docs/neo-protocol.md`; the interval is the `settings_read_s` setting.
- **Energy Interval:** A number (Configuration, 15-240 min in steps of 15) for how often the spa wakes to check the temperature. It writes register 0x59 (minutes, as hex) and the write is read back and verified like any other (look for `Change confirmed: register 0x59 = <minutes>` in the log; the spa's own Energy Interval menu should show the same). Around 30 minutes is advised; the spa ships at 240 (4 h). The reading and the heater depend on it: see the limitations below.
- **Filter change reminder:** "Change Filter Now" (button; the confirmation is done on the dashboard, see below; stores today as "Filter Last Changed", a configuration date that survives reboots), "Filter Change Frequency" (days, 1-730, default 180) and "Filter Change Required" (problem sensor: on when today minus the last change is more than the frequency; off until the button has been pressed once).
- **Factory reset (not active yet):** "Reset To Factory Default" button plus a "Confirm Factory Reset" switch (turns itself off after 30 s; the button does nothing unless it is on). The reset command is not known yet (`factory_reset_command: UNCONFIRMED`), so even when confirmed the firmware only logs `PRETEND: factory reset` and sends no frame.
- **Write verification:** Every write is read back (about 1 s later) and logged as "Change confirmed" or "Change NOT confirmed".
- **Clock sync:** With the Sync Spa Clock switch on, the spa clock is set from HA when the ESP32 or the spa starts, and corrected at an hourly check if it has drifted.
- **Protocol decoder:** `neo_frame_text.h` (`neo_frame_text()`) writes every RS-485 frame to the log in plain English (e.g. "Turning light on", "Register Update: heat mode = Economy").
- **Log levels:** INFO shows changes only, DEBUG shows every frame. The Log Level select in HA is kept in flash and applied at boot; the ESP32 logs `Log level at boot: <level>` (at INFO, so you see it unless the level is WARN or ERROR) and `Log level now: <level>` each time a log client connects. `log_level` in your wrapper is only the first-boot default. Entities refresh from the ESP32's register copy every second and send to HA only on a change or once a minute, so HA is not flooded.
- **Register watch:** `captures/registers/regwatch.py` compares the spa's registers with a baseline every day and flags unknown changes (it caught the Heater Overheat signature).
- **Jet 1 as a switch or a fan (compile option `show_jet1_as_multispeed_fan`, default `"false"`)**: false gives one Jet 1 switch that means High (on only at High; Low is the "Recirculation Active" sensor; turning it on presses the panel key until High is reached, checking the status frame after each press). true gives a Jet 1 Fan (Off / Low 50% / High 100%) plus Jet 1 Low and Jet 1 High switches, and no plain switch. Defined in `accessory.yaml` (core), `accessory_switch.yaml` and `accessory_fan.yaml`; `accessory.yaml` explains how to add an accessory for a different spa.
- **Learning Mode** (Configuration): finds where your spa reports each panel button. The ESP32 sends no commands (status requests only). Start from a clean slate: setpoint well below the water temperature, all pumps, recirculation and light off, no filter cycle running (the log lists any of these that are not met). Then press a panel button and read `LEARN MODE: Noticed change in $G0 status, field 4 changed from 00 to 80. Bits changed: 0x80` (field = `status_field`, bits = `status_bitmask`; messages the spa sends by itself read `Received message: ...`). Changes that happen on their own are ignored (water temperature, heater, at temperature, ozone, filter bits, clock; `learn_ignore_masks`). A Learn Note labels a press and shows what changed last time. It does not find the key code needed to press the button.

## Home Assistant Entities
Entity ids follow your ESPHome device name (here the device is "Hot Tub", so `switch.hot_tub_light`; if the device sits in an area HA may add the area, for example `switch.outside_hot_tub_light`). Home Assistant lists a device's entities alphabetically, so use a dashboard card (see Sample Card) to order them. Every entity has a hover description in HA.

### Controls
These change something on the spa. They are the ones to put on a dashboard.

| Entity | What it does |
|---|---|
| Hot Tub (climate) | The set temperature (60-104 F), heating status and the heat mode as presets Normal / Economy / Vacation (same setting as Heat Mode). Picking a preset leaves the set temperature to the spa. The spa has no heater off, so choosing Off does nothing. The card shows "heating" while the heater bit is on and "idle" otherwise. |
| Light (switch) | Tub light on/off (the panel Light key toggles it). Shows unknown while the spa is not answering. |
| Jet 1 (switch) | On = High only (the panel key is pressed until High is reached). Low is the Recirculation Active sensor. With `show_jet1_as_multispeed_fan: "true"` this switch is replaced by Jet 1 Fan (Off / Low 50% / High 100%) and the Jet 1 Low and Jet 1 High switches. |
| Jet 2 (switch) | Second pump or Option output (key set by `jet2_key`). Shows unknown while the spa is not answering. |
| Serenity (switch) | Starts Serenity mode for `serenity_minutes` (default 30): quiet mode with recirculation, the heater and Jet 2 off; the light is not affected. It ends by itself or at the panel. |
| Heat Mode (select) | Normal, Economy (the spa checks the water temperature less often) or Vacation (setpoint 60 F). See Heat modes below. |
| Rotate Display (switch) | Turns the panel display 180 degrees. |

#### Heat modes
Set with the **Hot Tub** preset or the **Heat Mode** select (the same setting, also on the spa's panel). Switching modes does not change your set temperature.

| Mode | What the spa does | Panel shows | Bus command |
|---|---|---|---|
| Normal | The panel's **Standard** mode, "for most users" (per manual): polls the water temperature every Energy Interval and heats to your set temperature. | (unverified) | `$S4,0,00` |
| Economy | The panel's **Energy Saving** mode: polls the water temperature every other Energy Interval (per manual; not measured here). | "E" icon | `$S4,0,01` |
| Vacation | Set temperature 60 F (per manual). | (unverified) | `$S4,0,02` |

Notes:
- **Normal:** measured on the tested tub, with Energy Interval at 30 minutes it ran the pump every 30 minutes and heated when the water needed it. Filter cycles and Silent Time replace or stop these runs. The heater only works while a pump runs.
- **Economy:** how far the water may drop between polls has not been measured. Filter cycles and Energy Interval behaviour in this mode are unverified.
- **Vacation:** the card and the spa keep reporting your normal set temperature (seen on the tested tub), not the 60 F the manual says the spa holds. Filter cycles and Energy Interval behaviour in this mode are unverified. Allow time to reheat after switching back.
- "Per manual" means the CalSpas manual LES746L (2021), Settings Screens (p.14).
- The climate entity's only real HVAC mode is **Heat**. **Off** is listed but does nothing, because the spa cannot turn its heater off.

Home Assistant actions (not entities): `send_frame`, `write_registers`, `set_filter_cycle`, `set_no_heat_time` and `set_silent_time`.

### Config
Settings that are kept in the spa or the ESP32 (they appear under Configuration on the device page).

| Entity | What it does |
|---|---|
| Filter Cycle 1-4 Start (time) | When each filter cycle starts. Manual defaults: cycle 1 at 8:00 AM, cycle 2 at 8:00 PM, 3 and 4 off. |
| Filter Cycle 1-4 Length (number, minutes) | How long each cycle runs (0 = off). |
| No Heat Time Start / Length | When the heater is blocked each day, and for how long. |
| Silent Time Start / Length | When the quiet period (pumps and ozone off) starts each day, and how long it lasts. |
| Energy Interval (number, 15-240 min, step 15) | How often the spa wakes to check the water temperature (register 0x59). The spa ships at 240; 30 is advised for cold climates. The write is read back and verified. |
| Temperature Units | Fahrenheit or Celsius on the panel and for the setpoint. |
| Language | Panel language. |
| Filter Last Changed (date) | Set by Change Filter Now; survives reboots. |
| Panel Lock (select) | Locks the panel: Off, Panel, Temp or Menu. |
| Change Filter Now (button) | Press after changing the filter: sets Filter Last Changed to today. Put a confirmation on the dashboard button (see "Confirming 'Change Filter Now' on the dashboard" below). |
| Filter Change Frequency (number, days) | How many days a filter lasts before Filter Change Required turns on (default 180). |
| Pipe Freeze Protection (switch) | Only with `pipe_temp_sensor` set. On (default): starts recirculation when the pipes drop below the trigger. See "Pipe freeze protection". |
| Pipe Freeze Trigger (number, 33-70 F) | Pipe temperature that starts recirculation (default 50). |
| Sync Spa Clock (switch) | On (default): the spa clock is set from HA time when the ESP32 starts, after the spa restarts, and at an hourly check when it is 60 s or more out. Off: the ESP32 never sets the clock. |
| Enable Hot Tub Control (switch) | Master switch. Off = listen only: the ESP32 sends nothing to the spa. |
| Learning Mode (switch) and Learn Note (text) | Sends no commands (status polling only) and logs each status change with the field and bits that changed. Type the Learn Note before pressing a panel button. Off after a reboot. |
| Log Level (select) | How much the ESP32 logs. Kept across reboots. |
| Reset To Factory Default (button) and Confirm Factory Reset (switch) | Not active yet: the command is unknown, so even when confirmed only a log line is written and nothing is sent. |
| Restart ESP32 (button) | Reboots the ESP32 only, not the spa. |

### Sensors
Read-only status.

| Entity | What it shows |
|---|---|
| Target Temperature | The setpoint in F. |
| Heater (text) | Off / Low (start-up, 110 V) / High (full power, 220 V; about 4.5 min after start-up). |
| At Target Temperature | On when the water has reached the setpoint. |
| Recirculation Active | Jet 1 on Low, run by the spa itself. |
| Energy Interval Run | The spa's own 60 s temperature-check run (Jet 1 Low) that starts every Energy Interval. |
| Active Filter Cycle | 0 = none running, 1-4 = the running filter cycle. |
| Priming | On while the spa primes after power-up. |
| Ozone | On while the ozone output is on. |
| No Heat Time Active / Silent Time Active | On while those daily schedules are in force. |
| Filter Change Required | On when the filter is older than Filter Change Frequency (off until the button has been pressed once). Counts as a Reminder in Hot Tub Alarm. |

The fault sensors (Heater Overheat, Freeze Warning and the rest) are listed under Alerts.

### Diagnostic

| Entity | What it shows |
|---|---|
| Bus Active | On while the spa answered within `bus_offline_s` (30 s). When off, the live values show unknown instead of going stale. |
| Config Loaded | On once the settings registers have been read. |
| Last Command Acked | On for `ack_ok_s` after the spa acknowledged a command. |
| Corrupt Frames / Unknown Messages | Counters of bad and unrecognised frames. Messages from the Waterway WiFi module are not counted; they log at DEBUG as "WiFi Module $nn message ignored". |
| Last Spa Boot / Last ESP32 Boot | When the spa and the ESP32 last restarted. |
| WiFi Signal / IP Address | The ESP32's WiFi signal and address. |
| Clock Format | The panel's 12/24 h setting. |

### Alerts
The firmware only reports problems. It never sends a phone alert; Home Assistant (Alert2 or an automation) does that. Three entities summarise the serious ones, so you need one rule instead of one per fault:

| Entity | What it shows |
|---|---|
| Hot Tub Alarm (binary sensor) | On while any included alarm is active. |
| Hot Tub Alarm Level (text) | `None`, `Reminder`, `Warning` or `Critical` (the highest active). |
| Hot Tub Alarms (text) | The active alarms, comma-separated, Critical first, then Warning, then Reminder, or `None`. Several can be active at once. |

They update within 1 second of a change. Each alarm can be left out with its `alarm_include_*` setting (set to `"false"` in the settings block).

| Alarm (problem sensor) | Level | Turns on when | Setting |
|---|---|---|---|
| Heater Overheat (Probable) | Critical | The spa's mode byte shows the heater overheat bit (the panel says "Heater Overheat, press RETURN"). Cleared only by a power cycle. | `alarm_include_heater_overheat` |
| Heating Without Pump | Critical | The heater has been on for `heater_no_pump_s` (60 s) with no pump running. | `alarm_include_heating_no_pump` |
| Freeze Warning | Critical | The water reads below `freeze_warn_f` (55 F); off again at `freeze_clear_f` (57 F). The reading freezes while the pump is off, so it can lag by up to one Energy Interval. | `alarm_include_freeze` |
| High Water Temperature | Critical | The water reads above `high_water_temp_f` (106 F); off again 1 F lower. | `alarm_include_high_water_temp` |
| Spa Not Responding (Bus Active off) | Warning | No frame from the spa for `bus_offline_s` (30 s). | `alarm_include_not_responding` |
| Commands Ignored | Warning | Two Jet or Light key presses in a row changed nothing (checked `key_check_ms`, 6 s, after the last press). | `alarm_include_cmds_ignored` |
| Recirculation Failure | Warning | Priming ended and no pump started within `recirc_fail_s` (60 s), or a filter cycle or Energy Interval run has no pump for that long. | `alarm_include_recirc_failure` |
| Filter Cycle Failure | Warning | A filter cycle should be running (2 min after its start, `filter_fail_s`) but the status shows none. Not checked in Silent Time, Serenity or priming. | `alarm_include_filter_failure` |
| Unknown Status Bits | Warning | An undocumented bit in the status frame was set in the last `unknown_bits_s` (60 s). Mostly useful on spas other than the tested one. | `alarm_include_unknown_bits` |
| Filter Change Required | Reminder | The filter is older than Filter Change Frequency days (the date is set by Change Filter Now). | `alarm_include_filter_change` |

Reminder is the lowest level: note that Hot Tub Alarm also turns on for it. Each alarm is also its own entity, so you can alert on one alone.

Example Alert2 alarm (the phone alert text is the contents of Hot Tub Alarms; use your own notifier; entity ids depend on your device and area names):

```yaml
- domain: home
  name: hot_tub_alarm_critical
  condition: "{{ is_state('binary_sensor.hot_tub_alarm','on') and is_state('sensor.hot_tub_alarm_level','Critical') }}"
  message: "{{ states('sensor.hot_tub_alarms') }}"
  priority: high
  title: Hot Tub Critical Alert
```

A second alarm with `'Warning'`, a lower priority and the title `Hot Tub Warning Alert` covers the Warning level, and a third with `'Reminder'`, title `Hot Tub Reminder` and a weekly repeat covers the Reminder level.

## Sample Card
### Stock card
No extra add-ons: Home Assistant's own thermostat card with the heat mode dropdown.

![The stock thermostat card](docs/img/stock-spa-card.png)

```yaml
type: thermostat
entity: climate.hot_tub
name: Hot Tub
show_current_as_primary: true
features:
  - type: climate-preset-modes
    style: dropdown
```

### Custom card
![The custom hot tub card](docs/img/custom-spa-card.png)

The card above is one `custom:vertical-stack-in-card` with a photo background, the thermostat, a row of status circles on the right, a title, the controls in the bottom row (Light, Jet 1, Jet 2, Serenity and a Heat Mode select).

**You need (from HACS):** card-mod, Bubble Card (v3), vertical-stack-in-card and Mushroom (chips for the title). Put your own photo at `/config/www/hot-tub.jpg` (served as `/local/hot-tub.jpg`; keep it small, a few hundred KB).

**Before you use it:** the entity ids assume the device is named "Hot Tub" (`switch.hot_tub_light`). If yours differ, replace the prefix. Replace `YOUR_DEVICE_ID` in the title with your device's id (open the device page and copy the last part of the URL), and change the title text "My Hot Tub" to your own. The status circles' hover texts, colours and sizes are card-mod CSS you can change in the same file. The last three cards are the alarm icon: a red pulsing circle for a Critical Hot Tub Alarm, an orange, slower-pulsing one for a Warning and a blue "i", slowest, for a Reminder, each hidden (taking no space) when Hot Tub Alarm is off; the hover text is the Hot Tub Alarms sensor and a tap opens your alarms page (change `/lovelace/alarms`).

<details>
<summary>Sample card YAML (click to expand)</summary>
  
```yaml
type: custom:vertical-stack-in-card
grid_options:
  columns: 12
card_mod:
  style: 'ha-card { position: relative; background: url(''/local/hot-tub.jpg'') center / cover no-repeat !important; }'
cards:
- type: thermostat
  entity: climate.hot_tub
  name: ''
  show_current_as_primary: true
  card_mod:
    style:
      .: |-
        ha-card { padding-right: 52px !important; background: transparent !important; box-shadow: none !important; text-shadow: 0 0 4px rgba(255,255,255,0.9); }
        .more-info { position: absolute !important; top: 8px !important; right: 6px !important; inset-inline-end: 6px !important; width: 28px !important; height: 28px !important; padding: 0 !important; margin: 0 !important; border-radius: 50% !important; background: rgba(255,255,255,0.5) !important; color: #000 !important; display: flex !important; align-items: center; justify-content: center; --mdc-icon-button-size: 28px; --ha-icon-button-size: 28px; --mdc-icon-size: 19px; }
      ha-state-control-climate-temperature$: |-
        .info { background: none !important; padding: 0 !important; }
        .info > * { background: rgba(255,255,255,0.7); border-radius: 10px; padding: 2px 12px; width: fit-content !important; max-width: fit-content !important; display: flex; justify-content: center; align-items: center; margin: 3px auto !important; }
        .main, .main ha-big-number { font-size: 48px !important; line-height: 54px !important; }
      ha-state-control-climate-temperature$ ha-control-circular-slider$: |-
        .background { opacity: 0.75 !important; }
        .arc-colored { opacity: 0.75 !important; }
      ha-state-control-climate-temperature$ ha-big-number$: ':host, .value, .main { font-size: 48px !important; line-height: 54px !important; }'
- type: button
  show_name: false
  show_state: false
  show_icon: true
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 14px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if states('sensor.hot_tub_heater') in ['Low','High'] else 'rgba(255,255,255,0.5)' }} !important; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; transform: scale(1.25); }
      ha-card:hover::after { content: '{{ 'Heater is on' if states('sensor.hot_tub_heater') in ['Low','High'] else 'Heater is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: scale(1.25) !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 57px; right: 6px; width: 28px; z-index: 2; }
  entity: sensor.hot_tub_heater
  icon: mdi:fire
  icon_height: 19px
- type: button
  show_name: false
  show_state: false
  show_icon: true
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 14px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if states('sensor.hot_tub_active_filter_cycle') | int(0) > 0 else 'rgba(255,255,255,0.5)' }} !important; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ 'Filter cycle is on' if states('sensor.hot_tub_active_filter_cycle') | int(0) > 0 else 'Filter cycle is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: none !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 91px; right: 6px; width: 28px; z-index: 2; }
  entity: sensor.hot_tub_active_filter_cycle
  icon: mdi:air-filter
  icon_height: 19px
- type: button
  show_name: false
  show_state: false
  show_icon: true
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 14px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if is_state('binary_sensor.hot_tub_recirculation_active','on') else 'rgba(255,255,255,0.5)' }} !important; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ 'Recirculation is on' if is_state('binary_sensor.hot_tub_recirculation_active','on') else 'Recirculation is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: none !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 125px; right: 6px; width: 28px; z-index: 2; }
  entity: binary_sensor.hot_tub_recirculation_active
  icon: mdi:sync
  icon_height: 19px
- type: button
  show_name: true
  show_state: false
  show_icon: false
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 15px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if is_state('binary_sensor.hot_tub_ozone','on') else 'rgba(255,255,255,0.5)' }} !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 18px; display: flex; }
      ha-card:hover::after { content: '{{ 'Ozone is on' if is_state('binary_sensor.hot_tub_ozone','on') else 'Ozone is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: none !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 159px; right: 6px; width: 28px; z-index: 2; }
  entity: binary_sensor.hot_tub_ozone
  name: Oz
- type: button
  show_name: false
  show_state: false
  show_icon: true
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 14px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if is_state('binary_sensor.hot_tub_priming','on') else 'rgba(255,255,255,0.5)' }} !important; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; transform: scale(1.5); }
      ha-card:hover::after { content: '{{ 'Priming is on' if is_state('binary_sensor.hot_tub_priming','on') else 'Priming is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: scale(1.5) !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 193px; right: 6px; width: 28px; z-index: 2; }
  entity: binary_sensor.hot_tub_priming
  icon: mdi:water-sync
  icon_height: 19px
- type: button
  show_name: false
  show_state: false
  show_icon: true
  tap_action:
    action: none
  hold_action:
    action: none
  card_mod:
    style: |-
      ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 7px !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; font-size: 14px; font-weight: 700; color: #000;
        background: {{ 'rgb(255,255,255)' if is_state('binary_sensor.hot_tub_bus_active','on') else 'rgba(255,255,255,0.5)' }} !important; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ 'Hot tub connection is on' if is_state('binary_sensor.hot_tub_bus_active','on') else 'Hot tub connection is off' }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      ha-card { cursor: default !important; }
      ha-ripple { display: none !important; }
      :host(:active) ha-state-icon, ha-card:focus-visible ha-state-icon { transform: none !important; }
      ha-state-icon { transition: none !important; }
      :host { position: absolute; top: 227px; right: 6px; width: 28px; z-index: 2; }
  entity: binary_sensor.hot_tub_bus_active
  icon: mdi:lan-connect
  icon_height: 19px
- type: custom:mushroom-chips-card
  chips:
  - type: template
    content: My Hot Tub
    tap_action:
      action: navigate
      navigation_path: /config/devices/device/YOUR_DEVICE_ID
  card_mod:
    style: |-
      ha-card { position: absolute; top: 6px; left: 6px; width: auto; max-width: 70%; z-index: 2; background: none !important; box-shadow: none !important; border: none !important; --chip-background: rgba(255,255,255,0.7); --chip-border-width: 0; --chip-box-shadow: none; --chip-icon-size: 26px; }
      .chip-container > *:nth-child(1) { --chip-font-size: 16px; --chip-height: 32px; font-weight: 600; color: rgb(0,0,0); }
      .chip-container { flex-direction: column; align-items: flex-start; gap: 4px; }
      .chip-container > * { position: relative; }

      .chip-container ha-icon, .chip-container span { filter: drop-shadow(0 0 2px rgba(255,255,255,0.95)) drop-shadow(0 0 3px rgba(0,0,0,0.55)); }
- type: horizontal-stack
  cards:
  - type: button
    entity: switch.hot_tub_light
    icon: mdi:lightbulb
    icon_height: 19px
    show_name: false
    show_state: false
    tap_action:
      action: toggle
    hold_action:
      action: none
    card_mod:
      style: |-
        ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 0 9px 14px !important;  border-radius: 50% !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; filter: drop-shadow(0 0 2px rgba(255,255,255,0.9));
          background: {{ 'rgba(0,188,212,0.6)' if is_state('switch.hot_tub_light','on') else 'rgba(178,235,242,0.6)' }} !important; }
        ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
        ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
        ha-card:hover::after { content: '{{ 'Light is on' if is_state('switch.hot_tub_light','on') else 'Light is off' }}'; position: absolute; bottom: 110%; left: 50%; transform: translateX(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
        :host { flex: 0 0 auto !important; align-self: flex-end; }
  - type: button
    entity: switch.hot_tub_jet_1
    icon: mdi:fan-speed-1
    icon_height: 19px
    show_name: false
    show_state: false
    tap_action:
      action: toggle
    hold_action:
      action: none
    card_mod:
      style: |-
        ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 0 9px 0px !important;  border-radius: 50% !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; filter: drop-shadow(0 0 2px rgba(255,255,255,0.9));
          background: {{ 'rgba(0,188,212,0.6)' if is_state('switch.hot_tub_jet_1','on') else 'rgba(178,235,242,0.6)' }} !important; }
        ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
        ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
        ha-card:hover::after { content: '{{ 'Jet 1 is on' if is_state('switch.hot_tub_jet_1','on') else 'Jet 1 is off' }}'; position: absolute; bottom: 110%; left: 50%; transform: translateX(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
        :host { flex: 0 0 auto !important; align-self: flex-end; }
  - type: button
    entity: switch.hot_tub_jet_2
    icon: mdi:fan-speed-2
    icon_height: 19px
    show_name: false
    show_state: false
    tap_action:
      action: toggle
    hold_action:
      action: none
    card_mod:
      style: |-
        ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 0 9px 0px !important;  border-radius: 50% !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; filter: drop-shadow(0 0 2px rgba(255,255,255,0.9));
          background: {{ 'rgba(0,188,212,0.6)' if is_state('switch.hot_tub_jet_2','on') else 'rgba(178,235,242,0.6)' }} !important; }
        ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
        ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
        ha-card:hover::after { content: '{{ 'Jet 2 is on' if is_state('switch.hot_tub_jet_2','on') else 'Jet 2 is off' }}'; position: absolute; bottom: 110%; left: 50%; transform: translateX(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
        :host { flex: 0 0 auto !important; align-self: flex-end; }
  - type: button
    entity: switch.hot_tub_serenity
    icon: mdi:meditation
    icon_height: 19px
    show_name: false
    show_state: false
    tap_action:
      action: toggle
    hold_action:
      action: none
    card_mod:
      style: |-
        ha-card { position: relative; overflow: visible !important; width: 28px !important; height: 28px !important; min-height: 0 !important; padding: 0 !important; margin: 0 0 9px 0px !important;  border-radius: 50% !important; box-shadow: none !important; border: none !important; display: flex !important; align-items: center; justify-content: center; filter: drop-shadow(0 0 2px rgba(255,255,255,0.9));
          background: {{ 'rgba(0,188,212,0.6)' if is_state('switch.hot_tub_serenity','on') else 'rgba(178,235,242,0.6)' }} !important; }
        ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
        ha-state-icon, ha-icon { color: #000 !important; --mdc-icon-size: 19px; width: 19px; height: 19px; min-width: 19px; min-height: 19px; flex: 0 0 19px; padding: 0 !important; margin: 0 !important; display: flex; align-items: center; justify-content: center; }
        ha-card:hover::after { content: '{{ 'Serenity is on' if is_state('switch.hot_tub_serenity','on') else 'Serenity is off' }}'; position: absolute; bottom: 110%; left: 50%; transform: translateX(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
        :host { flex: 0 0 auto !important; align-self: flex-end; }
- type: custom:bubble-card
  card_type: select
  entity: select.hot_tub_heat_mode
  name: Mode
  icon: mdi:fire
  show_state: true
  card_layout: normal
  styles: |-
    ha-card { --row-height: 30px; min-height: 30px !important; height: 30px !important; --bubble-main-background-color: rgba(255,255,255,0.5) !important; --bubble-select-background-color: rgba(255,255,255,0.5) !important; }
    .bubble-container { background: rgba(255,255,255,0.5) !important; border-radius: 15px !important; height: 30px !important; min-height: 30px !important; box-shadow: none !important; }
    .bubble-background { opacity: 0 !important; }
    .bubble-name, .bubble-state { color: #111 !important; }
    .bubble-icon-container { width: 24px !important; height: 24px !important; min-width: 24px !important; min-height: 24px !important; }
    .bubble-icon { --mdc-icon-size: 16px !important; }
    .bubble-name { font-size: 12px !important; line-height: 13px !important; }
    .bubble-state { font-size: 11px !important; line-height: 12px !important; }
    .bubble-dropdown-container { width: 24px !important; height: 24px !important; }
    .bubble-dropdown-arrow { width: 24px !important; height: 24px !important; --mdc-icon-size: 16px !important; }
    .bubble-dropdown-select { height: 24px !important; }
  card_mod:
    style: |-
      ha-card { background: none !important; box-shadow: none !important; border: none !important; margin: 0 8px 8px 0 !important; }
      :host { position: absolute; right: 0; bottom: 0; width: 240px; z-index: 2; }
- type: button
  icon: mdi:alert-octagon
  icon_height: 22px
  show_name: false
  show_state: false
  tap_action:
    action: navigate
    navigation_path: /lovelace/alarms
  hold_action:
    action: none
  card_mod:
    style: |-
      {% set demo_level = '' %}
      {% set demo_text = '' %}
      {% set level = demo_level or states('sensor.hot_tub_alarm_level') %}
      {% set on = demo_level != '' or is_state('binary_sensor.hot_tub_alarm','on') %}
      {% set txt = demo_text or states('sensor.hot_tub_alarms') %}
      @keyframes hta_pulse { 0%, 100% { transform: scale(1); box-shadow: 0 0 0 0 rgba(211,47,47,0.95); } 50% { transform: scale(1.18); box-shadow: 0 0 15px 11px rgba(211,47,47,0.15); } }
      ha-card { position: relative; overflow: visible !important; width: 37px !important; height: 37px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 50% !important; border: none !important; display: flex !important; align-items: center; justify-content: center; background: #d32f2f !important; animation: hta_pulse 1.2s ease-in-out infinite; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #fff !important; --mdc-icon-size: 22px; width: 22px; height: 22px; min-width: 22px; min-height: 22px; flex: 0 0 22px; display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ level | upper }}: {{ txt }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      :host { position: absolute; bottom: 76px; right: 51px; width: 37px; z-index: 3; display: {{ 'block' if on and level == 'Critical' else 'none' }}; }
- type: button
  icon: mdi:alert
  icon_height: 22px
  show_name: false
  show_state: false
  tap_action:
    action: navigate
    navigation_path: /lovelace/alarms
  hold_action:
    action: none
  card_mod:
    style: |-
      {% set demo_level = '' %}
      {% set demo_text = '' %}
      {% set level = demo_level or states('sensor.hot_tub_alarm_level') %}
      {% set on = demo_level != '' or is_state('binary_sensor.hot_tub_alarm','on') %}
      {% set txt = demo_text or states('sensor.hot_tub_alarms') %}
      @keyframes hta_pulse_w { 0%, 100% { transform: scale(1); box-shadow: 0 0 0 0 rgba(245,124,0,0.95); } 50% { transform: scale(1.18); box-shadow: 0 0 15px 11px rgba(245,124,0,0.15); } }
      ha-card { position: relative; overflow: visible !important; width: 37px !important; height: 37px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 50% !important; border: none !important; display: flex !important; align-items: center; justify-content: center; background: #f57c00 !important; animation: hta_pulse_w 2s ease-in-out infinite; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #fff !important; --mdc-icon-size: 22px; width: 22px; height: 22px; min-width: 22px; min-height: 22px; flex: 0 0 22px; display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ level | upper }}: {{ txt }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      :host { position: absolute; bottom: 76px; right: 51px; width: 37px; z-index: 3; display: {{ 'block' if on and level == 'Warning' else 'none' }}; }
- type: button
  icon: mdi:information-variant
  icon_height: 28px
  show_name: false
  show_state: false
  tap_action:
    action: navigate
    navigation_path: /lovelace/alarms
  hold_action:
    action: none
  card_mod:
    style: |-
      {% set demo_level = '' %}
      {% set demo_text = '' %}
      {% set level = demo_level or states('sensor.hot_tub_alarm_level') %}
      {% set on = demo_level != '' or is_state('binary_sensor.hot_tub_alarm','on') %}
      {% set txt = demo_text or states('sensor.hot_tub_alarms') %}
      @keyframes hta_pulse_r { 0%, 100% { transform: scale(1); box-shadow: 0 0 0 0 rgba(25,118,210,0.95); } 50% { transform: scale(1.18); box-shadow: 0 0 15px 11px rgba(25,118,210,0.15); } }
      ha-card { position: relative; overflow: visible !important; width: 37px !important; height: 37px !important; min-height: 0 !important; padding: 0 !important; margin: 0 !important; border-radius: 50% !important; border: none !important; display: flex !important; align-items: center; justify-content: center; background: #1976d2 !important; animation: hta_pulse_r 3s ease-in-out infinite; }
      ha-card > *, ha-card .container, ha-card .content, ha-card .icon { padding: 0 !important; margin: 0 !important; }
      ha-state-icon, ha-icon { color: #fff !important; --mdc-icon-size: 28px; width: 28px; height: 28px; min-width: 28px; min-height: 28px; flex: 0 0 28px; filter: drop-shadow(0.4px 0 0 #fff) drop-shadow(-0.4px 0 0 #fff); display: flex; align-items: center; justify-content: center; }
      ha-card:hover::after { content: '{{ level | upper }}: {{ txt }}'; position: absolute; right: 115%; top: 50%; transform: translateY(-50%); white-space: nowrap; background: rgba(33,33,33,0.9); color: #fff; font-size: 12px; padding: 3px 7px; border-radius: 6px; z-index: 10; pointer-events: none; font-weight: normal; line-height: normal; }
      :host { position: absolute; bottom: 76px; right: 51px; width: 37px; z-index: 3; display: {{ 'block' if on and level == 'Reminder' else 'none' }}; }
```

</details>

## Pipe freeze protection
Optional. Put a temperature sensor on the spa's pipes, add it to Home Assistant, and set its entity id in your wrapper:

```yaml
substitutions:
  pipe_temp_sensor: "sensor.spa_pipe_temperature"   # degrees F
```

The entity id is built into the firmware, so changing it needs a compile and install.

- When the pipes are below **Pipe Freeze Trigger** (50 F) and Jet 1 is off, the ESP32 presses the Jet 1 key once, which starts recirculation (Jet 1 low).
- The spa then heats if the water is below your set temperature, and stops the pump on its own timer. If the pipes are still cold, it is started again after `pipe_freeze_cooldown_min` (5).
- It works during Silent Time too. It never turns anything off and never changes the set temperature or heat mode.
- With the tub kept hot, the pipes may never get that cold. It matters most on Vacation or a low set temperature.
- It does nothing in Learning Mode, when Enable Hot Tub Control is off, or when the spa is not answering.

**It relies on Home Assistant.** If Home Assistant, WiFi or the sensor is down, there is no pipe temperature and no protection (a warning is logged). A sensor with a flat battery that keeps showing its last value is not detected.

## Limitations - Hot tub design

These come from how the spa itself works, not from this integration.
- **No heater off:** The spa has no command to turn the heater off. The thermostat still lists Off (ESPHome always does), but choosing it does nothing: nothing is sent and it stays on Heat. To cut back heating, use Vacation mode (about 60 F), the 60 F minimum setpoint, or a No Heat Time.
- **Temperature lag:** The temperature on the climate card may lag by up to the Energy Interval, because the spa only reports a real water temperature while a pump is running. The reading holds its last value otherwise, even for hours.
- **When the pump runs:** The pump only runs when manually activated, during a filter cycle, every Energy Interval (60 s of Jet 1 low), or while heating.
- **Heater needs a pump:** The heater only works while a pump is running, and it starts about 35 s after the pump does.
- **Reheating:** After reaching target, the spa will not heat again until the next Energy Interval. Cold climates should use a short value; warm climates can use a longer one.
- **Silent Time:** Energy Interval runs that fall inside Silent Time are skipped, not delayed, so the temperature can go unchecked overnight.
- **Short runs:** A pump run shorter than about 35 s cannot start the heater.
- **Overheat lockout:** After a Heater Overheat the spa stops heating until it is cleared at the panel (RETURN) or by a power cycle; there is no remote clear yet. Full report of the Dec 12-13 lockup: `docs/incident-2026-12-12-register-alert.md`.
- **Timeouts:** Jet and light timeouts (device timeouts) turn them off by themselves; their exact mapping is not yet confirmed.
- **Filter cycles and Energy Interval:** A filter cycle that is already running covers the Energy Interval run, so the two never show separately.

## Limitations - Integration
These come from the ESP32 design, the RS-485 bus and the code.
- **One master on JP18:** The WiFi header allows one master; with the Waterway module also connected, both share the pair and the ESP32 waits its turn.
- **One read at a time:** Register reads go through a single queue, one outstanding at a time, with a read timeout (`read_timeout_ms`).
- **Powered from the spa:** The ESP32 is powered from JP18, so it reboots whenever the spa does.
- **Polling:** The ESP32 asks for status only after 5 s of silence (`status_poll_s`); between replies, values can be up to a few seconds old.
- **Verification is best effort:** Writes are read back, but a spa that ignores a command only shows up as "Change NOT confirmed" or Commands Ignored.
- **Known commands only:** Only commands seen on the bus or in the app are sent. The RETURN key code, Cleaner Cycle, device timeouts, Service mode and factory reset are not known yet.
- **Entity order in HA:** Home Assistant lists a device's entities alphabetically and ESPHome cannot change that. Use a dashboard card to put controls in the order you want.
- **Panel-only screens:** Special Temp, Demo mode and Service mode are not available from Home Assistant.
- **Models:** Tested on one Neo 1500 only. Other tubs (the 2100, two-pump or blower variants) may need `jet2_key` or other register changes.
- **Time source:** The spa clock follows HA time; without a valid HA time the clock sync and schedule checks wait.
- **Flashing:** Updates go over the air from the ESPHome dashboard; nothing here flashes the board by itself.

## Outstanding Issues
- **Setting a filter cycle through the `set_filter_cycle` action also changes its days.** The action sends the start and length (`$S5`) and then `$T9` with "every day", which replaces whatever days the cycle had. The `$T9` format is also not settled (it has stored wrong day masks before, see `docs/neo-protocol.md`). The Filter Cycle start and length entities in Home Assistant send only `$S5` and leave the days alone. Until this is fixed, set filter days at the panel and don't use the action on a cycle that doesn't run every day.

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

### JP18 connector and cable
JP18 takes a **4-pin female Molex SL connector**. It is sometimes sold as a "DuPont MX2.54", but DuPont connectors usually do not have the clip that holds it in place, so they can work loose. The four pins are A, B, GND and 5 V (pin 4, which also powers the ESP32 from the spa; see the table above). The wiring and safety rules in this section and in [docs/neo-protocol.md](docs/neo-protocol.md) section 2.2 are the authority; this part only covers the plug and cable.

The author has not found a ready-made cable with the right connector on both ends, so for now you make one: solder (or crimp) the wires and cover the joints with heat-shrink tubing. Parts the author found:
- [Molex part page](https://www.molex.com/en-us/products/part-detail/50579404)
- [Lee's Electronics: DuPont MX2.54 4P housing with pins](https://leeselectronic.com/en/product/212261-dupont-connector-mx254-4p-housing-w-pins.html)
- [One of the few the author could find with a clip to hold it in place](https://www.aliexpress.us/item/3256812342284567.html) (AliExpress)
- [Grove cables needed for the RS-485 adapter](https://www.aliexpress.us/item/3256809343137262.html) (AliExpress)

Check the pin order against the board before connecting anything, and keep the breaker off while you do, as above.

![The JP18 connector on the spa controller](docs/img/jp18.png)

*The JP18 connector on the spa controller (WiFi port).*

*Adding pictures to this README:* put the image file in `docs/img/` and link it with a relative path, for example `![JP18 connector](docs/img/jp18-connector.jpg)`. GitHub shows it once the file is pushed. Keep each file under about 1 MB.

## Upgrading from earlier builds (entity changes, 2026-12-14/15)
**Firmware file renamed:** the firmware moved from `esphome-neo-spa.yaml` to `esphome-neo-core.yaml`. Change the include line in your device file to `!include esphome-neo-spa/esphome-neo-core.yaml`. A small `esphome-neo-spa.yaml` is still in the repository so the old line keeps working.

Renamed: Mandatory Recirculation is now **Energy Interval Run**; Recirculate Mode is now **Recirculation Active**; Serenity Mode is now **Serenity Mode Active** (the Serenity switch is unchanged); Learn mode is now **Learning Mode**. Removed: the Confirm Filter Change switch (2026-12-15, confirm on the dashboard instead), the Silent Time and No Heat Time summary text sensors (use the start and length entities), Hourly Recirculation Failure, Priming Stuck, Temp Stuck, Jet 1 State, Status Polling (polling is always on), Spa Counter 0x43 and WiFi Module Present. New: Heater Overheat (Probable), Unknown Status Bits, Freeze Warning, the filter change reminder entities, Reset To Factory Default (+ Confirm Factory Reset, sends nothing yet), the Energy Interval number and, with `show_jet1_as_multispeed_fan`, Jet 1 Fan / Low / High. Dashboards and alarms that use an old entity id need updating; the new entity ids follow the new names.

2026-12-16: **Filter Has Been Changed** is renamed **Change Filter Now** (same action; HA creates `button.hot_tub_change_filter_now`, delete the old button). Removed: the Filter Cycle 1-4 text summaries (use the start and length entities), Serenity Mode Active (use the Serenity switch), the Heat Mode text sensor (use the Heat Mode select) and Water Temperature (read the climate entity's `current_temperature`). Freeze Warning and High Water Temperature now show OK / Problem. Too Hot is renamed **High Water Temperature** (settings `high_water_temp_f`, `alarm_include_high_water_temp`). Removed: the Heating binary sensor (use Heater: Off / Low / High), the Auto Clock Sync After Reboot switch and the Sync Spa Clock button (both replaced by the **Sync Spa Clock** switch). After installing, delete the leftover entities in HA.

The **Hot Tub** climate entity is now an ESPHome template climate (same entity id). It adds the presets Normal / Economy / Vacation, the Heat Mode option "Energy Saving" is renamed **Economy**, and the entity no longer shows an "off" action. Needs ESPHome 2026.9 or newer.

## Files in this repository
- `pipe_freeze.yaml` (and the empty `pipe_freeze_off.yaml`): optional pipe freeze protection.
- `esphome-neo-core.yaml`: the firmware (UART, parser, commands, Home Assistant entities, polling). The settings block at the top holds every tunable.
- `esphome-neo-spa.yaml.sample`: a commented wrapper you copy and edit (see Installation).
- `esphome-neo-spa.yaml`: compatibility file for older installs; it only includes `esphome-neo-core.yaml`.
- `neo_frame_text.h`: plain-English text for frames in the ESP32 log; log text only, changes no behaviour.
- `neo_schedule.h`: schedule and date helpers; this one affects behaviour (Silent/No Heat Time Active, Filter Cycle Failure, Filter Change Required).
- `accessory.yaml`, `accessory_switch.yaml`, `accessory_fan.yaml`: Jet 1 as a switch or a fan; `accessory.yaml` explains how to add an accessory for a different spa.
- `docs/`: protocol and bus documentation (start with `docs/neo-protocol.md`).

## Installation (ESPHome)
1. Clone this repository into your ESPHome configuration folder, so you have `<config>/esphome-neo-spa/`.
2. Create your own device file in the config folder, e.g. `<config>/hot-tub.yaml`. It holds only what is specific to your install and pulls in the rest:

   ```yaml
   substitutions:
     name: neo-hot-tub          # device name on your network
     friendly_name: Hot Tub     # prefix for the Home Assistant entities
     log_level: INFO            # DEBUG logs every raw frame

   packages:
     waterway_neo: !include esphome-neo-spa/esphome-neo-core.yaml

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
3. Anything in the `substitutions:` block at the top of `esphome-neo-core.yaml` can be overridden the same way: pins (`rs485_tx`, `rs485_rx`, `rs485_en`), poll intervals, timeouts and thresholds, the Jet 2 key, the temperature range.
4. Compile and flash from the ESPHome Dashboard or CLI. To update later, `git pull` in `esphome-neo-spa/` and install again.

### Using as a remote package
You don't have to clone the repository. A wrapper can pull the firmware straight from GitHub; ESPHome clones it into `<config>/.esphome/packages/` by itself and nothing is copied into your config folder:

```yaml
substitutions:
  name: neo-hot-tub
  friendly_name: Hot Tub
  show_jet1_as_multispeed_fan: "false"   # "true" = Jet 1 as a Low/High fan instead of one switch

packages:
  waterway_neo: github://Timbo1966/esphome-neo-spa/esphome-neo-core.yaml@main

# api:, ota:, wifi: and captive_portal: as in the example above
```

`esphome-neo-spa.yaml.sample` in the repository root is a complete, commented wrapper with both the remote and the local-clone variants and every line you must change marked. The author's own wrapper is not committed because it holds keys and passwords. The remote route has not been tested end to end yet.

## Periodic settings check
The ESP32 re-reads the spa's settings (registers 0x3C-0x8B) 15 s after start-up and then every 10 minutes (`settings_read_s` and `startup_read_s` in the settings block). Setpoint, heat mode and units are announced by the spa at once; schedules (filter cycles, Silent Time, No Heat Time) changed on the panel are not, so they appear in HA at the next check. Changes made from HA show within about 1 s. What it reads and why: [`docs/neo-protocol.md`](docs/neo-protocol.md), "Periodic settings check".

## Logging
The firmware has DEBUG compiled in and starts at the `log_level` you set (INFO by default).

- **INFO:** only what changed, e.g. `RX: Status update: Temp changed to 103.0F, heater low`, `RX: Register Update: heat mode = Vacation`, `TX: Turning light on`. Status frames that change nothing, and the ESP32's own routine polls and their replies, are not shown. All lines use the tag `spa`. When a Silent Time or No Heat Time begins and ends (by the ESP32's clock), it logs "Silent Time starting" / "ending" and "No Heat Time starting" / "ending"; nothing when the length is 0.
- **DEBUG:** every frame on one line, raw frame then decoded text, plus what changed for status frames:
  ```
  RX: $G0,0,00,01,00,10,67,00,!,AA,55 | Water:103.0F, Target:104.0F, Heat mode:normal, Heater:off, At target:no, Jet1:low, Jet2:off, Light:off, Ozone:off, Filter cycle:none, Energy Interval run:no, Serenity:no, Priming:no (Temp changed to 103.0F)
  ```

Change the level at run time with the **Log Level** select (under the device's configuration entities in Home Assistant); it is remembered across reboots (`log_level` is only the first-boot default). Logs are only streamed to whoever is watching (ESPHome dashboard, HA's device logs); Home Assistant does not store them.

## Current Progress
- ✅ Receive and decode all status frames and reverse-engineered all known top panel commands and WiFi app commands.
- ✅ All top panel controls and settings confirmed working on Neo 1500 except Demo Mode, Service Mode and Special Temp.
- 🔄 Special Temp (one-time 105/106 °F boost): panel only. It sends nothing on the bus and isn't in any readable register.
- ✅ Controls function during post-boot priming and with or without the WiFi module
- ✅ Serenity: Serenity mode requires a duration, and cannot be disabled prematurely. At the moment, it's a boolean switch for convenience. Turning it ON sets it to `serenity_minutes`, default 30, changeable in code; Turning OFF sets it to 1 minute, which ends it quickly.
- 🔄 Untested on Neo 2100 but believed to work since the 2100 is compatible with the same WiFi module on which this is based

## Protocol Documentation
See [`docs/neo-protocol.md`](docs/neo-protocol.md) for frame structures, controller broadcasts, read and write commands with expected replies, bit maps and registers. 
See [`docs/neo-top-panel.md`](docs/neo-top-panel.md) for earlier RJ45 top panel Y-cable bus analysis. This path was abandoned because it was not possible to transmit with the top panel connected.

### Confirming "Change Filter Now" on the dashboard

The button acts at once; the confirmation lives in the dashboard card (Home Assistant asks before it presses):

```yaml
type: custom:mushroom-template-card   # any card that supports tap_action
entity: button.hot_tub_change_filter_now
primary: Filter changed
icon: mdi:air-filter
tap_action:
  action: perform-action
  perform_action: button.press
  target:
    entity_id: button.hot_tub_change_filter_now
  confirmation:
    text: "Mark the filter as changed today?"
```
