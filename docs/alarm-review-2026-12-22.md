# Hot tub alarm review, 2026-12-22

Read from `esphome-neo-core.yaml` (build of 2026-12-22 16:56, with the pending stale-display change noted at the end) and the three Alert2 alarms on Bailey.
D = data/code. G = guess. **Suggestion** = my proposal, not built.
Settings are the substitutions at the top of the YAML (`alarm_include_*` are all "true" today).

## 1. ESP32 alarm layer

The "Hot Tub Alarm" lambda (1 s interval, about line 930) adds each included condition to a Critical, Warning or Reminder list.
It publishes Hot Tub Alarms (names, Critical first, or "None"), Hot Tub Alarm Level (None / Reminder / Warning / Critical) and the Hot Tub Alarm binary sensor (on for any level but None).
Each condition below is read from the `.state` of its binary sensor. Most of the sensors below return "unknown" whenever Bus Active is off (no frame for `bus_offline_s` = 30 s); the table says which.

| Name | Level | Exact trigger | Suppressed by | Clears when | Needs fresh data? | Observed false positive / negative | Suggestion |
|---|---|---|---|---|---|---|---|
| Heater Overheat | Critical | `$G0` mode byte bit 0x02 set (f2_raw & 0x02). No timer. `alarm_include_heater_overheat` | the include switch; bus lost (sensor unknown) | the bit clears (needs a spa power cycle, D: Dec 12, Dec 21) | Yes: unknown when the bus is silent | D: 15:31:22 and 15:52:57 on Dec 21, 8 s and 9.7 s after the heater went high with no pump: correct and fast. D (checked in the ESPHome source 2026-12-22): with the bus silent the sensor is marked invalid in HA but the ESP32's stored value stays at the last reading, so a real overheat stays latched in the alarm | none needed |
| Heating Without Pump | Critical | heater_stage > 0 and no pump (recirculation, Jet 1, Jet 2) for `heater_no_pump_s` = 60 s. `alarm_include_heating_no_pump` | include switch; bus lost (timer resets) | pump on or heater off | Yes | D: 15:40:36 (heater low 15:39:36, 60 s), 16:06:00 (heater low 16:05:01). Both were real states in the bad boots. In the bad state the Overheat bit comes first (8-10 s), so this one only fires when the overheat bit doesn't | **Suggestion:** none needed; maybe shorten to 30 s |
| Freeze Warning | Critical | water < `freeze_warn_f` 55 F (internal Water Temperature); off at `freeze_clear_f` 57 F. `alarm_include_freeze` | include switch | water >= 57 F | Uses the last reading (keeps the last state with no reading, starts off) | D: the reading freezes with the pump off, so it only sees cooling after a pump has run (up to one Energy Interval, 30 min; in Silent Time up to 9 h, D: Dec 21 22:53-08:22). G: a freeze in Silent Time would go unseen | **Suggestion:** the spa-side or a separate air/pipe temperature sensor (the Pipe Freeze package) for Silent Time |
| High Water Temperature ("Too Hot") | Critical | water > `high_water_temp_f` 106 F; off at 105 F. `alarm_include_high_water_temp` | include switch | water <= 105 F | Last reading, keeps state with no reading | D: none today (max 98 F). G: with the frozen reading, a runaway between runs would show late | none |
| Spa Not Responding | Warning | `bus_ok` false (no frame for `bus_offline_s` 30 s). `alarm_include_not_responding` | include switch; **Listen Only Mode (added 16:48 Dec 21)** | a frame arrives | It is the bus state | D: fired during the Dec 21 spa power cycles; suppressed in Listen Only. G: in Listen Only a dead spa or a cut JP18 cable is no longer reported | **Suggestion:** in Listen Only, alarm when Last Update Age (new) exceeds a limit (for example 90 min, longer than Silent Time's gap plus a run), or when no Energy Interval run is seen for 2 intervals outside Silent Time |
| Commands Ignored | Warning | two key presses in a row (pump or light, checked `key_check_ms` 6 s after the last press) changed nothing. `alarm_include_cmds_ignored` | include switch; bus lost; Listen Only (keys are never sent, so the check never starts) | one press changes something | Yes | D: the 16:24 and 16:44 "funny panel" button storms were panel presses, not our commands, so they did not trigger it. Not seen today | none |
| Recirculation Failure | Warning | after priming ends, no pump within `recirc_fail_s` 60 s; or a filter cycle or Energy Interval run with no pump for 60 s. `alarm_include_recirc_failure` | include switch; bus lost; priming | pump starts | Yes | D: 15:27:12, 60 s after priming ended 15:26:12 in the bad boot (pump never started): true positive. G: could false-alarm if the ESP32 misses the pump frame | none |
| Filter Cycle Failure | Warning | a filter cycle is scheduled now (registers 0x5F, 0x64, 0x69, 0x6E and HA's clock) but the spa shows none for `filter_fail_s` 120 s. `alarm_include_filter_failure` | include switch; bus lost; registers not read yet; Silent Time (0x54); Serenity; priming | the spa shows a cycle, or the schedule window ends | Yes, and **HA's clock matching the spa's clock** | D: 09:06:00 after the 09:00:26 controller reset (true positive: the cycle was cut and never resumed; priming time is excluded, so 09:04:00 + 120 s). D: 18:59:29 false positive: the spa ran FC4 17:57:29-18:57:29 (G: spa clock 2.5 min ahead), so the schedule still said "scheduled" for 2 min after the real end; cleared 19:00:00. D: in Listen Only the bus is quiet, so it is mostly unknown | **Suggestion:** ignore the first and last 3 min of a window (clock slack), or use the spa's own clock (`$G2`) to evaluate the schedule |
| Unknown Status Bits | Warning | an undocumented bit in a `$G0` field was seen in the last `unknown_bits_s` 60 s. `alarm_include_unknown_bits` | include switch; bus lost | 60 s after the last unknown bit | Yes | D (Dec 21): field 4 = 0x10 after priming at four reboots (15:26, 15:39, 15:42, ~16:04); 0x30 at 15:42:40; mode 0x16/0x03 at 15:31 and 15:52; mode A0 for 4 s at 18:43:41 (alarm held until 18:44:41). The 0x10 bit repeated for minutes and kept the alarm on. G: it is a diagnostic, not a fault | **Suggestion:** document 0x10/0x20 (field 4) and 0x04 (mode) as known, keep the alarm only for new values; or drop the alarm level to Reminder |
| Filter Change Required | Reminder | days since Filter Last Changed > Filter Change Frequency (default 180). `alarm_include_filter_change` | include switch; date never set (stays off with a log line); HA time not valid | "Change Filter Now" sets the date | No (HA data only) | none seen | none |
| Hot Tub Alarm / Level / Alarms | n/a | summary of the above; level Critical > Warning > Reminder > None; published only on change | the include switches | all conditions clear | follows the conditions | D: overnight Dec 21-22: None, no events | none |

D (checked in the ESPHome source 2026-12-22): the alarm lambda reads each binary sensor's `.state`. When the bus is silent, the sensors that return `{}` publish nothing, and the 7 that `invalidate_state()` clear only the "has state" flag in HA. In both cases the stored `.state` keeps its **last value**.
So every fault alarm **stays latched at its last value** while the bus is silent (on stays on, off stays off), and is recomputed from the next frame. This corrects my first draft, which said they drop on silence.
Consequences (D): a real overheat is not lost between broadcasts; but a stale ON (for example Recirculation Failure, Heating Without Pump or Unknown Status Bits that was on at the last frame) stays on until the next frame, and the timers behind them restart then. Spa Not Responding is the only alarm that follows silence.

## 2. Alert2 layer (Bailey)

| Alarm | uiId | Condition | Delay / repeat | Phone notification | Quiet hours (21:00-07:00) | Clears |
|---|---|---|---|---|---|---|
| hot_tub_alarm_critical | 19 | `binary_sensor.hot_tub_alarm` on and `sensor.hot_tub_alarm_level` = Critical | no delay; repeats every 60 min; priority high, channel Critical | Tim's phone, title "Hot Tub Critical Alert", text = the alarm names | **Ignores quiet hours** (always notifies) | "Cleared: hot tub critical alarm gone" |
| hot_tub_alarm_warning | 20 | same, level = Warning | **60 s delay**; repeats every 60 min; priority medium, channel Warning | Tim's phone | **Waits**: no notifier during quiet hours (the alarm still shows on the dashboard) | "Cleared: hot tub warning alarm gone" |
| hot_tub_reminder | 11 | "Filter Change Required" in the alarm names, and (already on, or level = Reminder and not quiet) | repeats every 7 days; priority low, channel General | Tim's phone, title "Hot Tub Reminder" | Starts only outside quiet hours; once on it stays on | "Cleared: hot tub filter change recorded" |

D: no other Alert2 alarm watches the hot tub device itself. G: nothing alerts if the ESP32 goes offline (its entities become unavailable, which is not "on", so none of the three fires). **Suggestion:** an Alert2 alarm on `sensor.hot_tub_last_esp32_boot` or the ESP32's connectivity being unavailable for 30 min, Warning level.
D: the Warning alarm's 60 s delay equals `unknown_bits_s` 60 s, so a one-off 4 s Unknown Status Bits (the 18:43:41 A0 event) never reaches the phone (cleared at 18:44:41, exactly 60 s). G: a longer bit would.
G: if the ESP32 flaps an alarm on and off at each bus gap, Critical would send "cleared" and a new alert each time (no delay on Critical).

## 3. Interactions with today's changes

- **Temperature and setpoint stay shown (compiled 2026-12-22, not installed):** only the climate card values changed (Water Temperature °C and Target Temperature sensor and the climate target). The internal °F Water Temperature still goes NaN on silence, and it is the only input for Freeze Warning and High Water Temperature, so those alarms behave as before (keep the last state). No alarm logic changed.
- **Last Update Age badge:** display only; no alarm uses it yet (see the Spa Not Responding suggestion).
- **Listen Only Mode:** Spa Not Responding is suppressed. Commands Ignored cannot start. Filter Cycle Failure, Recirculation Failure and Heating Without Pump do not recompute on a silent bus, so they keep their last value (they can't newly fire between broadcasts, but a stale ON stays). The overheat bit still arrives when the spa broadcasts.
- **Clock:** Listen Only does not send the clock, so the spa clock may drift against HA's. That drift feeds the Filter Cycle Failure false positive (18:59:29).

## 4. Most important gaps and suggestions

1. **Stale alarm states:** while the bus is silent (most of the time in Listen Only) the fault alarms keep their last value, so a stale ON can persist for the 8-11 min gap and a stale OFF can hide a new fault until the next broadcast. **Suggestion:** show the age of the data next to the alarm (the Last Update Age badge already does), and decide per alarm whether stale ON should auto-clear after N min.
2. **Nothing alerts if the ESP32 or the bus is dead** (Spa Not Responding is off in Listen Only, and no Alert2 alarm watches the device). **Suggestion:** an alarm on Last Update Age and one on ESP32 availability.
3. **Filter Cycle Failure false positive when the clocks differ.** **Suggestion:** a 3 min slack at the window edges, or use the spa's clock.
4. **Unknown Status Bits is noisy and a diagnostic, not a fault.** **Suggestion:** mark the known bits (field 4 0x10/0x20, mode 0x04) as known; keep the alarm for new values only.
5. **Critical Alert2 has no delay and repeats each flap.** **Suggestion:** a 20 s delay on Critical, so a bus gap can't send clear and fire again.

> **2026-12-28 (Tim):** Heating Without Pump was removed (check, sensor, alert, logs and settings): the spa handles overheat on its own. Heater Overheat remains the Critical alarm.
