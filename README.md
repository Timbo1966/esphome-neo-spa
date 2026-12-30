# ESPHome Waterway Neo Spa Controller

This project provides HomeAssistant/MQTT control over Waterway Neo 1500/2100 hot tub controllers via an ESP32 and an RS-485 adapter connected to the WiFi expansion port JP18. 

Tested only on the Neo 1500 but believed to work on the 2100 as well. The 2100 offers optional daughter cards to control additional pumps and accessories. These are very likely to work (probably with some code tweaks), as is the Oasis line of pool controllers, however these are untested.

> **SAFETY WARNING & DISCLAIMER:** Spa packs operate on **220V 60A power**, presenting a **serious risk of severe injury or death from electrocution**. **Always turn off power at the main circuit breaker** before opening the Waterway Neo controller enclosure or connecting/disconnecting any wiring. Additionally, improper wiring, voltage mismatches, or bus collisions on the RS-485 WiFi port can permanently damage or blow your controller board. Building, wiring, and using this integration is done entirely at your own risk.

## Features

- It works by connecting an ESP32 with a RS-485 adapter into JP18, the Neo's WiFi module port. The ESP sends commands to the Neo controller, which thinks they are coming from the WiFI module and app. It works with the WiFi module still plugged in (with a Y-cable) or without it. The module and app are absolutely terrible, and the app does not run on modern Androids.  There is little reason to leave it connected.
- **100% local control:** No cloud, no API's.
- **Non-invasive connection:** Plugs into the JP18 RS-485 WiFi header on the mainboard; no splicing of the top panel wires.
- **Thermostat:** The ESP presents a Home Assistant climate entity for water temperature and setpoint, with the spa heat modes as presets: **Normal**, **Economy** (the panel calls it Energy Saving) and **Vacation**. It works with the stock thermostat card, including the "Climate preset modes" dropdown. It shows only what the spa reports, so a change appears once the spa confirms it. The card shows "heating" only while the spa's heater bit is set (`$G0` F4 bit 7 low, F6 bit 7 high), otherwise "idle". The spa has no heater off: Off is listed, but choosing it does nothing. 
- **Jets, light, Serenity:** Switches for Light, Jet 1 (on = high speed), Jet 2 and Serenity (on = `serenity_minutes`, 30 by default; some tubs need a different `pump2_panel_button` and status bit).
- **Pipe freeze protection (optional):** with a temperature sensor on the spa's pipes, the ESP32 starts recirculation (Jet 1 low) when the pipes drop below a trigger (default 50F), even in Silent Time or when pump is inactive. Once recirculation is active the spa should heat to your setpoint. The idea is to prevent unprotected pipes freezing even though the hot tub is not. With the tub kept hot, the pipes may never get that cold. It matters most on Vacation Mode or a low set temperature. **It depends on Home Assistant:** the pipe temperature comes from there, so if Home Assistant, WiFi or the sensor is down there is **no protection** (only a warning in the log). It does not notice a sensor stuck on its last value, cannot help if the power is out or the spa is not answering, raises no alarm, and has not yet been proven in a real freeze. Do not rely on it as your only freeze protection. To enable, edit the `pipe_temp_sensor`substitution in the wrapper yaml file, recompile and upload.

- **Schedules and settings:** Filter Cycles 1-4, No Heat Time and Silent Time (start time and length), Heat Mode (Normal / Economy / Vacation), Temperature Units, Language, Panel Lock (Off / Panel / Temp / Menu) and Rotate Display, set from HA. Panel changes show up too, because settings are re-read every 10 minutes (setpoint, heat mode and units are announced by the spa at once; schedule changes made on the panel appear at the next re-read). See "Periodic settings check" in `docs/neo-protocol.md`; the interval is the `settings_read_s` setting.
- **Energy Interval:** A number (Configuration, 15-240 min in steps of 15) for how often the spa wakes to check the temperature. It writes register 0x59 (minutes, as hex) and the write is read back and verified like any other (look for `Change confirmed: register 0x59 = <minutes>` in the log; the spa's own Energy Interval menu should show the same). Around 30 minutes is advised; the spa ships at 240 (4 h). The reading and the heater depend on it: see the limitations below.
- **Filter change reminder:** "Change Filter Now" (button; the confirmation is done on the dashboard, see below; stores today as "Filter Last Changed", a configuration date that survives reboots), "Filter Change Frequency" (days, 1-730, default 180) and "Filter Change Required" (problem sensor: on when today minus the last change is more than the frequency; off until the button has been pressed once).
- **Write verification:** Every write is read back (about 1 s later) and logged as "Change confirmed" or "Change NOT confirmed".
- **Clock sync:** With the Sync Spa Clock switch on, the ESP32 stays quiet while the spa starts up (nothing is sent until 10 s after the controller's last `$F2` probe), polls the status, checks the spa clock 10 s after that reply, and checks it every 5 minutes after that, and sets it from HA only when it is not set, 60 s or more out, or on the wrong day. A set that does not take is retried after 12 s.
- **Protocol decoder:** `neo_frame_text.h` (`neo_frame_text()`) writes every RS-485 frame to the log in plain English (e.g. "Turning light on", "Register Update: heat mode = Economy").
- **Log levels:** INFO shows changes only, DEBUG shows every frame. The Log Level select in HA is kept in flash and applied at boot; the ESP32 logs `Log level at boot: <level>` (at INFO, so you see it unless the level is WARN or ERROR) and `Log level now: <level>` each time a log client connects. `log_level` in your wrapper is only the first-boot default. Entities refresh from the ESP32's register copy every second and send to HA only on a change or once a minute, so HA is not flooded.
- **Register watch:** `captures/registers/regwatch.py` compares the spa's registers with a baseline every day and flags unknown changes (it caught the Heater Overheat signature).
- **Jet 1 switch:** one switch that means High (on only at High; Low is the "Recirculation Active" sensor). Turning it on presses the panel key until High is reached, checking the status frame after each press (at most 4 presses); turning it off from High presses until Off. How to find the key and status bits for a different spa: `docs/neo-protocol.md`, "Finding your spa's keys and status bits".
- **Learning Mode** (Configuration): finds where your spa reports each panel button. The ESP32 sends no commands (status requests only). Start from a clean slate: setpoint well below the water temperature, all pumps, recirculation and light off, no filter cycle running (the log lists any of these that are not met). Then press a panel button and read `Change in $G0 status: Field 3 changed from 00 to 80. Bits changed: 0x80` (field = F number = `status_field`, bits = `status_bitmask`; messages the spa sends by itself read `Received message: ...`). Changes that happen on their own are ignored (water temperature, heater, at temperature, ozone, filter bits, clock; `learn_ignore_masks`). It does not find the key code needed to press the button.

## Requirements

- ESPHome 2026.9 or newer

## Limitations - Hot tub design

These come from how the spa itself works, not from this integration.

- **No heater off:** The spa has no command to turn the heater off. The thermostat still lists Off (ESPHome always does), but choosing it does nothing: nothing is sent and it stays on Heat. To cut back heating, use Vacation mode (about 60 F), the 60 F minimum setpoint, or a No Heat Time.
- **Temperature lag:** The temperature on the climate card may lag under certain conditions. While heating or any pumps is running, it is very fast. But while sitting dormant in "Silent Mode" or "No Heat Mode" the pumps do not run, which means it does not report temperature changes.
- **When the pump runs:** The pump only runs when manually activated, during a filter cycle, every Energy Interval (60 s of Jet 1 low), or while heating.
- **Heater needs a pump:** The heater only works while a pump is running, and it starts about 35 s after the pump does. If the pump shuts off for any reason so does the heather (to prevent overheating)
- **Reheating:** After reaching target, the spa will not heat again until the next Energy Interval. Cold climates should use a short value; warm climates can use a longer one.
- **Silent Time:** Energy Interval runs that fall inside Silent Time are skipped, not delayed, so the temperature can go unchecked overnight.
- **Short runs:** A pump run shorter than about 35 s cannot start the heater.
- **Overheat lockout:** After a Heater Overheat the spa stops heating until it is cleared at the panel (RETURN) or by a power cycle; there is no remote clear at the moment although I am looking at this.
- **Timeouts:** Jets and lights have timeouts set in HA or the top panel.

## Limitations - Integration

These come from the ESP32 design, the RS-485 bus and the code.

- **One master on JP18:** The WiFi header allows one master; with the Waterway module also connected, both share the pair and the ESP32 waits its turn.

- **One read at a time:** Register reads go through a single queue, one outstanding at a time, with a read timeout (`read_timeout_ms`).

- **Powered from the spa:** The ESP32 is powered from JP18, so it reboots whenever the spa does.

- **Features not available:** Special Temp (105-106F), Demo mode and Service mode are not available from Home Assistant.

- **Models:** Tested on Neo 1500 only but believed to work on a 2100 because both spas use the same WiFi module, on which the project was based. Some tubs may come with other pump and accessory configurations and require configuration tweaking. 

- **Time source:** The spa clock follows HA time; without a valid HA time the clock sync and schedule checks do not function.

  

## Ongoing Development

- **Setting a filter cycle through the `set_filter_cycle` action also changes its days.** The action sends the start and length (`$S5`) and then `$T9` with "every day", which replaces whatever days the cycle had. The `$T9` format is also not settled (it has stored wrong day masks before, see `docs/neo-protocol.md`). The Filter Cycle start and length entities in Home Assistant send only `$S5` and leave the days alone. Until this is fixed, set filter days at the panel and don't use the action on a cycle that doesn't run every day.
- **Known commands only:** Only commands seen on the bus or in the app are sent. The RETURN key code, Cleaner Cycle, some device timeouts and service mode are not known yet.



## Home Assistant Entities

Entity ids follow your ESPHome device name (here the device is "Hot Tub", so `switch.hot_tub_light`; if the device sits in an area HA may add the area, for example `switch.outside_hot_tub_light`). Home Assistant lists a device's entities alphabetically, so use a dashboard card (see Sample Card) to order them. Every entity has a hover description in HA.

### Controls

These change something on the spa. They are the ones to put on a dashboard.

| Entity                  | What it does                                                 |
| ----------------------- | ------------------------------------------------------------ |
| Hot Tub (climate)       | The set temperature (60-104 F), heating status and the heat mode as presets Normal / Economy / Vacation (same setting as Heat Mode). Picking a preset leaves the set temperature to the spa. The spa has no heater off, so choosing Off does nothing. The card shows "heating" while the heater bit is on and "idle" otherwise. |
| Light (switch)          | Tub light on/off (the panel Light key toggles it). Keeps its last value while the spa is silent (see Last Update Age). |
| Jet 1 (switch)          | On = High only (the panel key is pressed until High is reached). Low is the Recirculation Active sensor. |
| Jet 2 (switch)          | Second pump or "Option" output. The key is `pump2_panel_button` (default `0x08`) and the state is read from `pump2_status_field` / `pump2_status_bitmask` (default `<heat>` bit 0x01). For a real second pump use `0x01`, `2` and `0x04`. Keeps its last value while the spa is silent (see Last Update Age). |
| Serenity (switch)       | Starts Serenity mode for `serenity_minutes` (default 30): quiet mode with recirculation, the heater and jets off; the light is not affected. It ends by itself or at the panel. |
| Heat Mode (select)      | Normal, Economy (the spa checks the water temperature less often) or Vacation (setpoint 60 F). See Heat modes below. |
| Rotate Display (switch) | Turns the panel display 180 degrees.                         |

#### Heat modes

Set with the **Hot Tub** preset or the **Heat Mode** select (the same setting, also on the spa's panel). Switching modes does not change your set temperature.

| Mode     | What the spa does                                            |
| -------- | ------------------------------------------------------------ |
| Normal   | The panel's **Standard** mode, "for most users" (per manual): polls the water temperature every Energy Interval and heats to your set temperature. |
| Economy  | The panel's **Energy Saving** mode: polls the water temperature every other Energy Interval (per manual; not measured here). |
| Vacation | Set temperature 60 F (per manual).                           |
| Notes:   |                                                              |

- **Normal:** measured on the tested tub, with Energy Interval at 30 minutes it ran the pump every 30 minutes and heated when the water needed it. Filter cycles and Silent Time replace or stop these runs. The heater only works while a pump runs.
- **Economy:** how far the water may drop between polls has not been measured. Filter cycles and Energy Interval behaviour in this mode are unverified.
- **Vacation:** the card and the spa keep reporting your normal set temperature (seen on the tested tub), not the 60 F the manual says the spa holds. Filter cycles and Energy Interval behaviour in this mode are unverified. Allow time to reheat after switching back.
- "Per manual" means the CalSpas manual LES746L.
- The climate entity's only real HVAC mode is **Heat**. **Off** is listed but does nothing, because the spa cannot turn its heater off.
  Home Assistant actions (not entities): `send_frame`, `write_registers`, `set_filter_cycle`, `set_no_heat_time` and `set_silent_time`.

### Configuration

Settings that are kept in the spa or the ESP32 (they appear under Configuration on the device page).

| Entity                                                       | What it does                                                 |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| Filter Cycle 1-4 Start (time)                                | When each filter cycle starts. Manual defaults: cycle 1 at 8:00 AM, cycle 2 at 8:00 PM, 3 and 4 off. |
| Filter Cycle 1-4 Length (number, minutes)                    | How long each cycle runs (0 = off).                          |
| No Heat Time (time) / No Heat Time Duration                    | When the heater is blocked each day, and for how long.       |
| Silent Time / Silent Time Duration                           | When the quiet period (pumps and ozone off) starts each day, and how long it lasts. |
| Energy Interval (number, 15-240 min, step 15)                | How often the spa wakes to check the water temperature (register 0x59). The spa ships at 240; 30 is advised for cold climates. The write is read back and verified. |
| Temperature Units                                            | Fahrenheit or Celsius on the panel and for the setpoint.     |
| Language                                                     | Panel language.                                              |
| Filter Last Changed (date)                                   | Set by Change Filter Now; survives reboots.                  |
| Panel Lock (select)                                          | Locks the panel: Off, Panel, Temp or Menu.                   |
| Change Filter Now (button)                                   | Press after changing the filter: sets Filter Last Changed to today. Put a confirmation on the dashboard button (see "Confirming 'Change Filter Now' on the dashboard" below). |
| Filter Change Frequency (number, days)                       | How many days a filter lasts before Filter Change Required turns on (default 180). |
| Clock Set Delay (number, seconds)                            | Seconds to wait after priming ends before the ESP32 may set the spa clock (default 60; 0 = right after priming). The wait restarts at every ESP32 start and spa reboot. |
| Pipe Freeze Protection (switch)                              | Only with `pipe_temp_sensor` set. On (default): starts recirculation when the pipes drop below the trigger. See "Pipe freeze protection". |
| Pipe Freeze Trigger (number, 33-70 F)                        | Pipe temperature that starts recirculation (default 50).     |
| Simulate WiFi Module (switch)                                | On: when the controller asks "WiFi module there?" (`$F2,0`, at every spa boot) the ESP32 answers `$F2,0,6E` about 0.25 s later, as a real WiFi module does. Off (default): no answer. Never answers in Listen Only or Learning Mode. |
| Register Load (switch)                                       | On (default): the ESP32 reads the spa settings registers at start-up and every 10 min. Off: no scheduled settings reads (test aid); only status and clock polls are sent. |
| Sync Spa Clock (switch)                                      | On (default): a clock poll 10 s after the first status reply of the start-up (see Quiet start-up in the protocol doc) and every 5 min, and the clock is set from HA time only when it is not set, 60 s or more out, or on the wrong day, and only after the Clock Set Delay (seconds, default 60) has passed since priming ended. Off: the ESP32 never sets the clock. |
| Wait until priming finishes to transmit (switch)             | Off (default): normal. On: while the spa is priming (about 4 min after power-up) the ESP32 sends only the `$G0` status polls; everything else waits, and sending resumes 10 s after priming ends. |
| Listen Only Mode (switch)                                    | Off (default): normal. On: the ESP32 sends nothing at all to the spa (no commands, keys, polls, register reads, clock sync or Pipe Freeze presses) and only listens. Kept across reboots. HA values then refresh only when the spa broadcasts (Energy Interval runs, changes). |
| Learning Mode (switch)                                       | Kept across reboots (a WARN at boot says when it is on; Listen Only Mode overrides it). Sends no commands (status polling only) and logs each status change with the field and bits that changed. Off after a reboot. |
| Log Level (select)                                           | How much the ESP32 logs. Kept across reboots.                |
| Restart ESP32 (button)                                       | Reboots the ESP32 only, not the spa.                         |

### Sensors

| Entity                                                       | What it shows                                                |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| Target Temperature                                           | The setpoint in F.                                           |
| Heater State (text)                                          | Off / Low (start-up, 110 V) / High (full power, 220 V; about 4.5 min after start-up). |
| At Target Temperature                                        | On when the water has reached the setpoint.                  |
| Recirculation Active                                         | Jet 1 on Low, run by the spa itself.                         |
| Energy Interval Active                                       | The spa's own 60 s temperature-check run (Jet 1 Low) that starts every Energy Interval. |
| Filter Cycle Active                                          | 0 = none running, 1-4 = the running filter cycle.            |
| Priming Active                                               | On while the spa primes after power-up.                      |
| Ozone Generator Active                                       | On while the ozone output is on.                             |
| No Heat Time Active / Silent Time Active                     | On while those daily schedules are in force.                 |
| Filter Change Required                                       | On when the filter is older than Filter Change Frequency (off until the button has been pressed once). Counts as a Reminder in Hot Tub Alarm. |
| The fault sensors (Heater Overheat Alert, Freeze Warning Alert and the rest) are listed under Alerts. |                                                              |

### Diagnostic

| Entity                            | What it shows                                                |
| --------------------------------- | ------------------------------------------------------------ |
| Bus Active                        | On while the spa answered within `bus_offline_s` (30 s). When off, every other value keeps its last reading (Tim, 2026-12-23); Last Update Age says how old it is and the card shows a "Last Update" badge over 10 min. |
| Config Loaded                     | On once the settings registers have been read.               |
| Last Command Acked                | On for `ack_ok_s` after the spa acknowledged a command.      |
| Corrupt Frames / Unknown Messages | Counters of bad and unrecognised frames. Messages from the Waterway WiFi module are not counted; they show in the log as a normal RX line. |
| Last Spa Boot / Last ESP32 Boot   | When the spa and the ESP32 last restarted.                   |
| WiFi Signal / IP Address          | The ESP32's WiFi signal and address.                         |
| Spa Clock                         | The spa's own clock as mm-dd-yy hh:mm am\|pm (read every 5 min and counted forward); "Not set" until the clock is set after a power-up. |
| Clock Format                      | The panel's 12/24 h setting.                                 |

### Alerts

The firmware only reports problems. It never sends a phone alert; Home Assistant (Alert2 or an automation) does that. Three entities summarise the serious ones, so you need one rule instead of one per fault:

| Entity                                                       | What it shows                                                |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| Hot Tub Alarm (binary sensor)                                | On while any included alarm is active.                       |
| Hot Tub Alarm Level (text)                                   | `None`, `Reminder`, `Warning` or `Critical` (the highest active). |
| Hot Tub Alarm Detail (text)                                        | The active alarms, comma-separated, Critical first, then Warning, then Reminder, or `None`. Several can be active at once. |
| They update within 1 second of a change. Each alarm can be left out with its `alarm_include_*` setting (set to `"false"` in the settings block). |                                                              |
| Alarm (problem sensor)                                       | Level                                                        |
| ---                                                          | ---                                                          |
| Heater Overheat Alert                                        | Critical                                                     |
| Freeze Warning Alert                                         | Critical                                                     |
| High Water Temperature Alert                                 | Critical                                                     |
| Spa Offline Alert                                            | Warning (normal mode: no frame for 30 s. Listen Only Mode: no frame for one Energy Interval plus 10 min, never inside Silent Time, counted from its end; the Energy Interval and Silent Time are not saved, so after an ESP32 reboot it waits until the spa announces them) |
| Commands Ignored Alert                                       | Warning                                                      |
| Recirculation Failure Alert                                  | Warning                                                      |
| Filter Cycle Failure Alert                                   | Warning                                                      |
| Unknown Status Bits Alert                                    | Warning                                                      |
| Filter Change Required                                       | Reminder                                                     |
| Reminder is the lowest level: note that Hot Tub Alarm also turns on for it. Each alarm is also its own entity, so you can alert on one alone. |                                                              |
| Example Alert2 alarm (the phone alert text is the contents of Hot Tub Alarm Detail; use your own notifier; entity ids depend on your device and area names): |                                                              |

```yaml
- domain: home
  name: hot_tub_alarm_critical
  condition: "{{ is_state('binary_sensor.hot_tub_alarm','on') and is_state('sensor.hot_tub_alarm_level','Critical') }}"
  message: "{{ states('sensor.hot_tub_alarms') }}"
  priority: high
  title: Hot Tub Critical Alert
```

A second alarm with `'Warning'`, a lower priority and the title `Hot Tub Warning Alert` covers the Warning level, and a third with `'Reminder'`, title `Hot Tub Reminder` and a weekly repeat covers the Reminder level.

## Sample Home Assistant Cards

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

### My custom card

![The custom hot tub card](docs/img/custom-spa-card.png) 
The card above is one `custom:vertical-stack-in-card` with a photo background, the thermostat, a row of status circles on the right, a title, the controls in the bottom row (Light, Jet 1, Jet 2, Serenity and a Heat Mode select).
**You need (from HACS/Marketplace):** card-mod, Bubble Card (v3), vertical-stack-in-card and Mushroom (chips for the title). 

**To change the picture:** Put your own photo at `/config/www/hot-tub.jpg` (served as `/local/hot-tub.jpg`; keep it small, a few hundred KB). Or, use a different filename. Save it anywhere under `/config/www/`, and change the URL in the card-mod's style. Adding `?v=2` to the URL makes browsers fetch the new file. If the old picture lingers, clear the browser cache or hard-refresh.

**Before you use it:** the entity ids assume the device is named "Hot Tub" (`switch.hot_tub_light`). If yours differ, replace the prefix. Replace `YOUR_DEVICE_ID` in the title with your device's id (open the device page and copy the last part of the URL), and change the title text "My Hot Tub" to your own. The status circles' hover texts, colours and sizes are card-mod CSS you can change in the same file. The last three cards are the alarm icon: a red pulsing circle for a Critical Hot Tub Alarm, an orange, slower-pulsing one for a Warning and a blue "i", slowest, for a Reminder, each hidden (taking no space) when Hot Tub Alarm is off; the hover text is the Hot Tub Alarms sensor and a tap opens your alarms page (change `/lovelace/alarms`).

[Download custom card YAML here](docs/sample-card.yaml)



## Hardware

**Spa Controller:** Waterway Neo 1500/2100. All testing done on the 1500 but the2100 should work as well.

**Bus:** JP18 on the Neo controller. Designed for their (lousy) WiFi module. Runs at 9600 baud, 8N1, ASCII frames.

## ![jp18](C:\Users\Tim\Downloads\jp18.png)

JP18 takes a **4-pin female Molex SL connector**. It is sometimes sold as a "DuPont MX2.54", but DuPont connectors usually do not have the clip that holds it in place, so they can work loose. The four pins are Pin4:GND (Leftmost), Pin3:Data-A, Pin2:Data-B, and Pin1:+5v (Rightmost). Connect them wrong or short them together with sloppy use of a multimeter probe and it will blow the entire board. (Ask me how I know). The end that connects to the RS-485 adapters can vary. They are often Grove connectors. Mine is currently soldered. I have not found a ready-made cable with the right connector on both ends, so for now you make one: solder (or crimp) the wires and cover the joints with heat-shrink tubing. Parts the author found:

[Molex connector](https://www.molex.com/en-us/products/part-detail/50579404)

[Connector only](https://leeselectronic.com/en/product/212261-dupont-connector-mx254-4p-housing-w-pins.html)

[Locking connector with pigtail](https://www.aliexpress.us/item/3256812342284567.html) or search AliExpress for "MX2.54 DuPont Housing with Lock"

[Grove cables for M5Stack products](https://www.aliexpress.us/item/3256809343137262.html)

Check the pin order against the board before connecting anything, and keep the breaker off while you do, as above.

> [!CAUTION]
>
> ***When connecting the cable to JP18 your fingers are an inch away from 220V AC @ 60A, so don't get lazy and leave the breaker on!***

### Prototype I

**ESP Microcontroller:** M5Stack AtomS3 Lite (ESP32-S3), however most any ESP device should suffice.

**Transceiver:** MAX3485 RS-485 board with an EN (DE + /RE) pin, 3.3 V, however other RS-485 devices may work

The author tried multiple RS-485 adapters (M5 U094 and M5Stack RS485-ISO) that use auto-direction TX/RX control and neither worked. RX worked but it would not TX. Finally a MAX3485 chip with a driver-enable pin "EN" wired to an ESP32 GPIO was used, and everything worked. 

At one point during testing, it was observed that with the WiFi module connected along with the ESP32 and a Y-cable, the voltage between A-B when idle was only 0.06v. This is too low for reliable operation. Without the WiFi module, idle A-B was 3.87v which is ideal. Therefore, 330Ω bias resistors were added from A to VCC and from B to GND. This pulled the data "A" and "B" lines high and low, and the MAX3485 worked with the WiFi module connected simultaneously.

Once the WiFi module was removed, the bias resistors were also removed, and the system continued to function.

What's not clear is whether an auto-direction RS-485 adapter would function (with our without bias resistors) *in the absence of the WiFi module*.  Further testing is planned.  See [docs/rs485-auto-direction.md](docs/rs485-auto-direction.md) for more background.

The auto-direction adapters tend to be packaged nicely whereas the MAX3485 is just a chip that needs soldering 

Materials:

- ESP32 (I used an M5Stack Atom Lite) - $8
  [AtomS3 Lite ESP32S3 Dev Kit | m5stack-store](https://shop.m5stack.com/products/atoms3-lite-esp32s3-dev-kit)
- RS-485 transceiver MAX3485 - Pack of 5 for $9
  [Amazon.com: MusRock 5pcs MAX3485 TTL to RS485 Serial Transceiver Module 3.3V Unidirectional Compact Board : Electronics](https://www.amazon.com/dp/B0FTFXT876)
- This did not work because it uses auto-directional TX/RX sensing: [Isolated RS485 Unit | m5stack-store](https://shop.m5stack.com/products/isolated-rs485-unit)

- I ordered one of these, it looks like a good option to solder the RS485 into place in a neat package that the Atom snaps into
  [ATOMIC DIY Proto Kit for ATOM series | m5stack-store](https://shop.m5stack.com/products/atomic-proto-kit)

![prototype](G:\Git\esphome-neo-spa\docs\img\prototype.jpg) 

![wiring-diagram](L:\My Drive\_Rocky Mountain High, Hi Meadow Dr, Bailey\Cal Spa hot tub\wiring-diagram.png) 

 

### Prototype II

*Thanks to @simcole for helping with testing*

This configuration used a single module containing an ESP32 and a RS-485 in one neat package, DIN mountable

This unit supports hardware TX/RX and thus avoids the problems encountered with the auto-sensing models. This is a far superior package to my initial prototype

![image-20261219150337641](docs\img\waveshare-esp32-s3-rs485-can.png) 



## Wiring

### Wiring Diagram

 



| Neo Controller Port (JP18) | RS-485 Module            | ESP32 Pin | Notes                                                        |
| :------------------------- | :----------------------- | :-------- | :----------------------------------------------------------- |
| Pin3: A                    | `A`                      | —         | RS-485 pair                                                  |
| Pin2: B                    | `B`                      | —         | RS-485 pair                                                  |
| Pin4: GND                  | `GND`                    | `GND`     | Common ground between the spa bus and the ESP32              |
| —                          | `VCC`                    | `3V3`     | Power the MAX3485 from the ESP32's 3.3 V (not 5V or you will blow it) |
| Pin1: 5V                   | —                        | `5V`      | Powers the ESP32 from the spa. Never connect USB at the same time |
| —                          | `RO` (board label "TXD") | `GPIO6`   | UART RX                                                      |
| —                          | `DI` (board label "RXD") | `GPIO7`   | UART TX                                                      |
| —                          | `EN` (DE / RE)           | `GPIO5`   | Direction control, high while transmitting                   |



## Files in this repository

*THIS SECTION NEEDS REVIEW*

- `pipe_freeze.yaml` (and the empty `pipe_freeze_off.yaml`): optional pipe freeze protection.
- `esphome-neo-core.yaml`: the firmware (UART, parser, commands, Home Assistant entities, polling). The settings block at the top holds every tunable.
- `esphome-neo-spa.yaml.sample`: a commented wrapper you copy and edit (see Installation).
- `esphome-neo-spa.yaml`: compatibility file for older installs; it only includes `esphome-neo-core.yaml`.
- `neo_frame_text.h`: plain-English text for frames in the ESP32 log; log text only, changes no behaviour.
- `neo_schedule.h`: schedule and date helpers; this one affects behaviour (Silent/No Heat Time Active, Filter Cycle Failure, Filter Change Required).
- `docs/`: protocol and bus documentation (start with `docs/neo-protocol.md`).

## Installation (ESPHome)

### Option 1 - Use as a remote package

You don't have to clone the repository. A wrapper can pull the firmware straight from GitHub. 

Using ESPhome for Windows or the HA app, create a new device with an empty configuration and paste the code from esphome-neo-spa.yaml.sample. Here is an example below. Be sure to use the sample file because contents may will change over time and docs may lag behind.

Or from a terminal, create hot-tub.yaml in the ESPhome config directory and paste the code into it.  There is also a sample file  `esphome-neo-spa.yaml.sample` in the repo that you can modify to suit your environment. It is a complete, commented wrapper with both the remote and the local-clone variants and every line you must change marked. 

- The board name and type in `esp32:` must match your hardware.
- The first flash is by USB. After that, Wi-Fi flashing (OTA) works.

```yaml
# esphome-neo-spa.yaml.sample - a starting point for YOUR device file (the "wrapper").
#
# Copy this to your ESPHome config folder under your own name (for example my-hot-tub.yaml) and change every
# line marked  <-- CHANGE.  The wrapper holds only what is specific to your install: names, secrets, WiFi.
# All the firmware lives in esphome-neo-core.yaml, which the "packages:" section below pulls in.
# Secrets: every secret below is a "!secret name". Put the real values in your own "secrets.yaml" in the ESPHome config dir

substitutions:
  name: neo-hot-tub            # <-- CHANGE: device name on your network (lowercase, dashes, no spaces)
  friendly_name: Hot Tub       # <-- CHANGE: prefix of the entity names in Home Assistant
                               # It can be changed later from the "Log Level" select and is remembered.
  
  # ---- ESP32 to RS485 pins ----
  # Enter the pins you used on your ESP32 to connect to the RS-485 adapter
  rs485_tx: GPIO7
  rs485_rx: GPIO6
  rs485_en: GPIO5          # board EN (DE + /RE tied): high = transmit

  # ---- logging ----
  log_level: INFO          # level at the first boot after a flash: ERROR, WARN, INFO or DEBUG (after that the Log Level select is remembered)

  # ---- climate limits (degF) ----
  temp_min:  "60"
  temp_max:  "104"         # the panel enforces 104
  temp_step: "1"

  # ---- Pumps (shown as "Jet 1" and "Jet 2" in HA). To find these values for another spa, see docs/neo-protocol.md, "Finding your spa's keys and status bits" ----

  # Pump 1 ("Jet 1" in HA): the two-speed pump, stepped by ONE key (off -> low -> high -> off).
  pump1_panel_button: "0x00"      # key code sent by panel that steps pump1
  pump1_status_field: "2"         # $G0 status field (F number) that shows status of pump 1 (see docs/neo-protocol.md)
  pump1_status_bitmask: "0x03"    # bits of that field: 0x00 off, 0x01 low, 0x02 high

  # Pump 2 ("Jet 2" in HA): one on/off key. Tubs differ. Some tubs call it an "Option"
  # If it's "Pump2" then the panel key is 0x01, the status field is F2, and the status bit is 0x04. 
  # If it's "Option" then the panel key is 0x08, the status field is F4, and the status bit is 0x01.
  pump2_panel_button: "0x08"      # key code sent by panel that toggeles pump2 
  pump2_status_field: "4"         # $G0 status field (F number) that shows status of pump 2 
  pump2_status_bitmask: "0x01"    # bits of that field that mean on 

  # Pipe freeze protection: a Home Assistant temperature sensor on the spa pipes (degrees F). Leave out for none.
  # pipe_temp_sensor: "sensor.spa_pipe_temperature"

  #############################################################################################
  # Any other setting in the substitutions block at the top of esphome-neo-core.yaml can be overridden here
  # the same way (pins, timings, thresholds, the pump 2 key and status bit).
  #############################################################################################

packages:
  # Option 1 - Loaded from github
  waterway_neo: github://Timbo1966/esphome-neo-spa/esphome-neo-core.yaml@main   # @main = newest; use a tag such as v1.0 to pin a version
  # Option 2 - Installed locally
  # waterway_neo: !include esphome-neo-spa/esphome-neo-core.yaml

api:
  encryption:
    key: !secret hot_tub_api_key       # <-- CHANGE: name of the secret holding your API key
                                       #     (create one with: esphome wizard, or any 32-byte base64 string)

ota:
  - platform: esphome
    encryption: {}                     # over-the-air updates are encrypted with the same key as the api above
                                       # (no separate OTA password needed). Older ESPHome versions need
                                       # "password: !secret hot_tub_ota_password" here instead.

wifi:
  ssid: !secret wifi_ssid              # <-- CHANGE: your WiFi name secret
  password: !secret wifi_password      # <-- CHANGE: your WiFi password secret
  ap:                                  # fallback hotspot if WiFi fails
    ssid: "${friendly_name} Fallback"
    password: !secret hot_tub_ap_password    # <-- CHANGE: name of the fallback hotspot password secret
  # use_address: 192.168.1.50          # <-- only if ESPHome cannot find the board by name (another network,
  #                                    #     a cloud server, some Docker setups): give the board a fixed
  #                                    #     address on your router and put it here.

captive_portal:

```

### Option 2 - Clone

1. Clone the repo into your ESPHome configuration folder, so you have `<config>/esphome-neo-spa/`.

2. Create your own device file in the config folder, e.g. `<config>/hot-tub.yaml`. It holds only what is specific to your install and pulls in the rest from `<config>/esphome-neo-spa/esphome-neo-core.yaml`.  Copy and paste from `esphome-neo-spa.yaml.sample` and modify to suit.

3. Change substitutions as desired to suit your environment in either `<config>/hot-tub.yaml` and `<config>/esphome-neo-spa/esphome-neo-core.yaml` such as pins (`rs485_tx`, `rs485_rx`, `rs485_en`), poll intervals, timeouts and thresholds, the pump 2 key and status bit, the temperature range, etc
   
4. Compile and flash.

   


## Logging

*THIS SECTION NEEDS REVIEW*

The firmware has DEBUG compiled in and starts at the `log_level` you set (INFO by default).

- **INFO:** only what changed, each with the frame it came from in parentheses, e.g. `Status update: Temp is 103.0F, heater low ($G0,0,00,00,00,10,67,80)`, `Register Update: heat mode = Vacation (register 0x5D)`, `Setting temperature to 104F ($S3,0,68)`, `Setting Jet 1 to high, press 1 ($A0,0,00)`. Status frames that change nothing, and the ESP32's own routine polls and their replies, are not shown. All lines use the tag `spa`. When a Silent Time or No Heat Time begins and ends (by the ESP32's clock), it logs "Silent Time starting" / "ending" and "No Heat Time starting" / "ending"; nothing when the length is 0.

- **DEBUG:** every frame on one line, raw frame then decoded text, plus what changed for status frames:

  ```
  RX: $G0,0,00,01,00,10,67,00,!,AA,55 | Temp:103.0F, Heater:Off, At target:no, Jet1:low, Jet2:off, Light:off, Ozone:off, Filter cycle:none, Energy Interval run:no, Serenity:no, Priming:no, Overheat:no (Temp is 103.0F)
  ```

  Change the level at run time with the **Log Level** select (under the device's configuration entities in Home Assistant); it is remembered across reboots (`log_level` is only the first-boot default). Logs are only streamed to whoever is watching (ESPHome dashboard, HA's device logs); Home Assistant does not store them.

## Current Progress

*THIS SECTION NEEDS REVIEW*

- ✅ Receive and decode all status frames and reverse-engineered all known top panel commands and WiFi app commands.
- ✅ All top panel controls and settings confirmed working on Neo 1500 except Demo Mode, Service Mode and Special Temp.
- 🔄 Special Temp (one-time 105/106 °F boost): panel only. It sends nothing on the bus and isn't in any readable register.
- ✅ Controls function during post-boot priming and with or without the WiFi module
- ✅ Serenity: Serenity mode requires a duration, and cannot be disabled prematurely. At the moment, it's a boolean switch for convenience. Turning it ON sets it to `serenity_minutes`, default 30, changeable in code; Turning OFF sets it to 1 minute, which ends it quickly.
- 🔄 Untested on Neo 2100 but believed to work since the 2100 is compatible with the same WiFi module on which this is based



## Documentation

See [`docs/neo-protocol.md`](docs/neo-protocol.md) for frame structures, controller broadcasts, read and write commands with expected replies, bit maps and registers. 
See [`docs/neo-top-panel.md`](docs/neo-top-panel.md) for earlier RJ45 top panel Y-cable bus analysis. This path was abandoned because it was not possible to transmit with the top panel connected.

