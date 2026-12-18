# Incident 2026-12-12: heater overheat, no heating since 4:59 PM, and the register alert of 2026-12-13

Times are Mountain (MST). Sources: daily ESP logs (`captures/neo-logs/`), register dumps
(`captures/registers/`), the Home Assistant recorder database (read-only queries). Written 2026-12-13 after the
06:00 `regwatch.py` check flagged unknown registers. Nothing was changed on the spa, the ESP32 or HA while
investigating this.

> Note 2026-12-14: the ESP's hourly recirculation test and its `Hourly Recirculation Failure` sensor mentioned below were removed; see `docs/archive/hourly-run-removed-2026-12-14.md`.

## Current status (updated 2026-12-15 18:50 MT) - read this first

This file is the single report of the Dec 12-13 lockup. The sections below keep the exact timeline and the analysis as written
on Dec 12-14; this section is the up-to-date picture and wins wherever they differ.

**What happened.** Heater Overheat on the panel (Dec 12 about 16:50 MT), keys ignored, pump never started, cleared only by
a power cycle (guest, Dec 13 09:34 MT). Same register signature as the Dec 4 panel lockup.

**What we now use to detect it.**
- Heater Overheat (Probable) binary sensor = `$G0` mode byte bit 0x02 (`03` while priming). This is the detector. It has not set since Dec 13.
- Register signature 0x06 / 0x07 / 0x09 / 0x1A-0x1D (identical on Dec 4 and Dec 12-13). Read daily by `captures/registers/regwatch.py`; not in the 10-minute settings read (owner, 2026-12-15).
- Unknown Status Bits binary sensor flags any undocumented `$G0` bit for 60 s so new behaviour is learned.
- Alert2 alarms on Home Assistant: `cabin_hot_tub_heater_overheat` (Critical, always notifies, reminders every 60 min), `cabin_hot_tub_unknown_status_bits` (Warning), `cabin_hot_tub_bus_offline` (Warning), `cabin_hot_tub_freeze_warning` (Critical).

**Probable cause (not proven):** no flow or an air lock at the pump/heater loop. Both heater runs after the Dec 12 restarts had no circulation-pump flag and ended 8 s after full power. Check water level, filter and the pump union (breaker off). Safety first; the owner decides.

**Things we changed because of it.**
- Temp Stuck sensor and alarm: built Dec 13-14, **removed 2026-12-15**. It false-alarmed whenever the water sat above the setpoint with the pump off, because the spa only measures while a pump runs (reading frozen). The Heater Overheat bit is the real detector.
- Freeze Warning (new 2026-12-15): on below 55 F, off at 57 F (`freeze_warn_f`, `freeze_clear_f`). Same caveat: the reading freezes while the pump is off, so it only sees cooling after a pump has run. With a short Energy Interval the pump runs often enough to refresh it.
- Energy Interval (register 0x59, minutes as hex). Write confirmed 2026-12-15 11:30 MT: `$A9,1,01,59,0F` -> `$A7,0,01,59,0F`, "Write verified", number read 15. Shipped at 240 min (4 h); the owner set 15 (the minimum). The spa runs a pump for a temperature check each interval, and the heater starts about 35 s after the pump.
- Polling: the ESP32 listens for the spa's own `$G0` and asks (`$G0,0`) only after 5 s of silence; settings (`$A4`, 0x3C-0x8B) are read 15 s after start and every 10 min. Bus Active never dropped between Dec 5 and Dec 15 (it did 4 times on Dec 4, before polling existed).
- The ESP's hourly recirculation run and its failure sensor were removed Dec 14 (`docs/archive/hourly-run-removed-2026-12-14.md`). Priming Stuck was removed too.

**Spa review Dec 14 09:00 to Dec 15 09:52 MT:** normal. No Heater Overheat, no unknown bits, no filter-cycle failure, no write-verification failures. The only false alarms were Temp Stuck (now gone).

**Heater/pump correlation:** see the section of that name below (Dec 5-14 logs). Short version: the spa never started a circulation pump by itself because of low temperature in any log; every pump start was a filter cycle, the spa's Energy Interval run, or a key press. Medium confidence; a clean test has not been run.

**Still unknown.**
- What exactly clears the state besides a power cycle (RETURN key code unknown; panel RETURN did nothing on Dec 12).
- What registers 0x06 / 0x07 / 0x09 / 0x1A-0x1D mean (fault history? locked flag? both guesses).
- Whether the spa starts the pump itself when cold (clean test pending).
- Cause: air lock or no flow is a hypothesis only.

**To-do.**
- Monday reminder items: filter-cycle day-mask (`$T9`) format (about Dec 24), device timeouts, Cleaner Cycle command, RETURN key code, the clean pump-start test.
- If Heater Overheat sets again: note the time, read the registers at once (`$A4` 0x00, 0x0A, 0x14), power-cycle, check the pump and the water level.
- Keep CLAUDE.md and `docs/neo-protocol.md` in step with this section.

## Summary as of 2026-12-13 10:30 MT (historical)

- **Recovered on Dec 13 at 09:34 MT:** a power cycle by the guest brought the spa up in normal priming (mode 01), it
  ended priming by timer, started the circulation pump by itself, and the heater has run High since 09:45:26 with no trip
  (see "Recovery"). RETURN was not needed. The rest of this summary describes the failure before that.
- The spa stopped heating on Dec 12 (after 16:59:49, with a brief run at 14:23) until that power cycle. A guest saw "Heater Overheat, press RETURN to exit"
  on the panel at about 4:50 PM MT; RETURN did nothing. A breaker reset at about 4:54 PM MT let the heater run
  once more, for about 5 minutes, then it shut off again at 4:59:49 PM and has been off since.
- Both heater runs after the spa restarts (14:18 and 16:55) ran **with no circulation pump flag**, and each ended
  8 seconds after the heater went to full power. The morning run (07:00 to ~14:10) had Jet 1 low
  ("Recirculate Mode") on the whole time and ran for 7 hours.
- The `$G0` mode byte was `03` (priming bit plus an unknown bit) at 16:30. The firmware only treats `01` as
  priming, so HA never showed it and the hourly recirculation test kept
  pressing keys at a spa that ignored them.
- The 06:00 register check on Dec 13 flagged registers 0x06, 0x07, 0x09 and 0x1A-0x1D, the same bytes seen
  in the Dec 4 lockup.
- Not known: the physical cause (air lock or no flow in the heater loop is the leading idea, not confirmed),
  and whether RETURN at the panel clears the state.

## Time zones (checked 2026-12-13)

- **Everything in this document is Mountain (MST, UTC-7)** unless it says "guest-reported" or "ET".
- The Home Assistant Pi, HA and the ESP32 clock run in Mountain. The spa clock is set by the ESP32 from HA time
  (16:54:55 MT), and the guest read "4:54 PM" on the panel, so the spa clock is correct.
- myserver's own system clock is UTC, but the ESP log lines are stamped by the ESP32 (Mountain) and the daily log
  files rotate at 00:00 MT. HA's database stores UTC epoch times; I converted them with -7 h.
- **Guest and chat times the owner relayed look 2 hours ahead (Eastern).** Supporting evidence, converting -2 h:
  "breaker reset ~6:55 PM" = 4:55 PM MT, and the log shows the spa boot at 16:53:36 (ESP) / 16:54:35 (spa boot
  dump); "thought it was fine at 6:59 PM" = 4:59 PM MT, which is the 8-second heater High pulse at 16:59:41-49;
  the owner says they did not send a message at "11:13 PM" Mountain, so that is 9:13 PM MT. All converted times below are marked
  "(guest, converted)" and are approximate.

## Guest observations and how they fit the logs

Guest and chat times are as the owner relayed them (Eastern); the converted Mountain time is approximate.

**~6:50 PM ET (about 16:50 MT, converted)**
The guest saw "Heater Overheat, press RETURN to exit" on the panel. Pressing RETURN did nothing.
The ESP32 never sees error text, so no log line shows it. The heater had been Off since 14:23:10, and the keys the owner sent
from HA at 16:38:58-16:39:05 (Jet 2, Jet 1) changed nothing.

**~6:55 PM ET (about 16:53-16:55 MT, converted)**
The guest reset the breaker. The panel clock then read 4:54 PM and the water read 78 °F (odd).
Log: ESP32 boot 16:53:36, spa boot dump 16:54:35, priming flag off 16:54:41 with `Temp changed to 78.0F`, clock set
by the ESP32 at 16:54:55.

**~6:56-6:58 PM ET (about 16:56-16:58 MT, converted)**
The owner asked the guest: when you press Jet 1 and Jet 2, do they circulate vigorously?
The guest answered: "Jet 1 no. Jet 2 yes. And Jet 2 goes through two intensities."
Log (panel presses, no ESP32 transmit at those times) show the **Jet 1 pump stepping low, high, off**:
16:56:19 low, 16:56:27 high, 16:56:30 off, 16:56:38 low, 16:56:44 high, 16:56:45 off, 16:57:58 low, 16:58:00 high, 16:58:04 off.
**No Jet 2 (Option output) change appears in that window**: `heat` bit 0 and the Jet 2 switch never changed.
On this tub Jet 2 is a plain toggle (neo-protocol.md `$A0,0,08`), but the pump that steps low/high is the bus "Jet 1".
So the "two intensities" the guest saw is what the controller calls Jet 1, and the button the guest called "Jet 1"
produced no bus change (Assumed: label mix-up, not resolved).
The owner's idea: Jet 1 (the circulation pump) may be air-locked and not circulating, which causes the heater overheat.

**~6:59 PM ET (about 16:59 MT, converted)**
They thought it was fine. Log: heater Low at 16:55:16, High at 16:59:41, Off at 16:59:49.

**~11:13 PM ET (about 21:13 MT, converted)**
The owner told the guest the problem had returned. Log: Temp Stuck ON since 18:23:05, Commands Ignored since 18:00:06, Hourly
Recirculation Failure since 18:00:10; Alert2 renotifies at :02 and :23 each hour (21:02, 21:23).

## Timeline (all MT, one timestamp per line)

Guest and owner-reported times are marked "(guest)" or "(owner)".

Dec 11
- 17:29:52 ESP32 boot (flash of the firmware built 13:42). Source: HA `Last ESP32 Boot`.

Dec 12, overnight and morning
- Overnight: setpoint 60, water 57-60 °F, heater Off, no alarms.
- 07:00:00 schedule sets 100 °F.
- 07:00:01 Jet 1 low ("Recirculate Mode") on.
- 07:00:37 heater Low.
- 07:05:03 heater High (stays on).
- 09:00:00 filter cycle 1 starts, ozone on; ends 10:00:00. Normal.
- 07:00-12:27 water 46 to 96 °F, about 9 °F/h overall and 7-8 °F/h hourly from 08:00.
- 10:35:40 start of a hole in myserver's ESP log capture (ends 13:56:24; probably the Tailscale problem, Assumed).
- 12:15:49 and 12:24:34 HA restarts while the owner worked on a Tailscale problem (Alert2 bus_offline resets).
- 12:27:44 last water reading HA recorded before it went down: 95/96 °F.
- 12:28 HA down (Tailscale work); not recording.
- 12:30-13:45 (owner) topped up the tub with cold water, so the water fell to 88-89 °F. Explained.
- 13:43:44 ESP32 reboot (see "ESP32 reboot at 13:43:44" below).
- 13:55:42 The Home Assistant Pi back up (boot time).
- 13:56:59 HA recording again.
- 13:50-14:10 water 88-90 °F flipping 89/90 every few seconds; heater reported High and Recirculate Mode ON.

Dec 12, the failure
- 14:10:20 register dump taken (file `haywire-20261212-141020.json`); top panel haywire; registers still normal. The owner recalls about 2:11-2:12 PM.
- 14:13:36 ESP32 boot (HA `Last ESP32 Boot`), when the owner power-cycled the spa. The ESP is powered from JP18.
- 14:13:58 Recirculate Mode goes OFF and **never comes back on by itself**.
- 14:13:59 HA `Last Spa Boot` value (21:13:59 UTC).
- 14:14:07 first log line after the boot (a register read with no reply).
- 14:14:15 spa boot dump (register dump frames) begins.
- 14:14:20 ESP32 sets the spa clock.
- 14:18:03 priming flag off (the firmware tests `== 0x01`).
- 14:18:37 heater Low, no pump flag.
- 14:23:02-14:23:10 High for 8 s, then Off. HA kept showing "heating" (virtual thermostat).
- 14:43:47 register dump: 0x06, 0x07, 0x09, 0x1A-0x1D changed (`postreboot-20261212-144347.json`).
- 16:30:26 Log Level select set to DEBUG from HA by the tooling user `dc5cad3d` (see "Who set DEBUG at 16:30" below).
- 16:30:32.723 raw `$G0,0,03,00,00,10,5A,00`: **mode byte 03**, heater bits clear, 90 °F; repeated at 16:30:38.675.
- 16:30:40 Log Level set back to INFO (same user).
- 16:38:58-16:39:14 keys from HA (Jet 2, Jet 1) changed nothing; target set to 102.
- ~16:50 (guest) panel shows "Heater Overheat, press RETURN to exit"; RETURN does nothing.
- 16:53:36 ESP32 boot.
- 16:53 (guest) reset the breaker. The ESP32 is powered from JP18, so it reboots with the spa.
- 16:54:35 spa boot dump (`Spa boot dump: spa restarted`); HA `Last Spa Boot` 16:54:35.
- 16:54:41 priming flag off, water reads 78 °F.
- 16:54:55 ESP32 sets the spa clock.
- 16:55:16 heater Low, no pump flag.
- 16:56:17 target set to 103 from HA.
- 16:56:19-16:58:04 Jet 1 pump presses (low, high, off) from the panel; water 78 to 88 °F.
- 16:59:41-16:59:49 High for 8 s, then Off; Off ever since.
- 17:03:12-17:03:19 keys from HA (Jet 1, Jet 2) changed nothing.
- 17:10:03-17:10:09 keys from HA (light, Jet 1, Jet 2) changed nothing.
- 17:18:35 target set to 60.
- 17:18:40-17:18:43 keys from HA (light, Jet 1, Jet 2) changed nothing. Overheat has probably reoccurred.
- 17:52:27 OTA flash of the 17:40 build, which added the alarm sensors (Heating Without Pump, Temp Stuck, Commands Ignored, Hourly Recirculation Failure, etc.); they did not exist before this.
- 17:53:05 ESP32 boot, status line `Temp 87.0F, heater off`.
- 17:57:33-17:57:40 "Key press changed nothing" #1.
- 18:00:00-18:00:10 hourly recirculation sends Jet 1 low; no pump after 10 s.
- 18:00:06 Commands Ignored ON.
- 18:00:10 Hourly Recirculation Failure ON.
- 18:23:05 Temp Stuck ON.
- 17:53 to now water frozen at exactly 87.0 °F, heater Off, no corrupt frames.

Dec 13
- 06:00:01 register check flags 0x06, 0x07, 0x09, 0x1A-0x1D.
- 07:56 state unchanged: 87 °F, target 60, heater Off.

## Recovery (Dec 13, MT)

The guest power-cycled the spa. Everything below is from the ESP log (DEBUG from 09:34:57.900; INFO before that).

- 09:32:19 new firmware (built 09:21:17) installed by the owner; 09:32:25.532 first mode-byte line: `Mode byte 03 (bit outside 0x51 set)`, status line `priming on`, 87.0 °F, heater off.
- 09:33:43.555 last frame before the power cycle: `$G0,0,03,00,00,10,57,00` (mode 03, 87 °F, target 60).
- 09:34:05.817 first frame after: `Mode byte 01`, water 100 °F (the spa's power-up value), ozone on, priming on.
- 09:34:09.642 ESP32 boot (Last ESP32 Boot); the ESP is powered from JP18, so it came up with the spa.
- 09:34:10.350 `Spa boot dump: spa restarted`; ESP set the spa clock at 09:34:10.277. Register dump frames from 09:34:10 to 09:34:34. They were logged at INFO, so their contents are not in the log (see below).
- 09:34:57.900 Log Level set to DEBUG (owner, via HA).
- 09:37:25.352 Jet 1 low from the panel (during priming), 09:37:35.971 high, 09:37:39.067 off.
- 09:37:57.395 Jet 2 on (heat bit 0), 09:38:02.555 Jet 2 off. Jet 2 is a plain on/off toggle.
- 09:38:35.223 `Mode byte 01 -> 00`: priming ended 4 min 25 s after the first frame (about 4:30 after power-up).
- 09:38:35.247 Jet 1 low ("Recirculate Mode", pumps `01`) started **by itself** in the same moment. This did not happen after the 14:13:58 and 16:54 restarts yesterday.
- 09:38:36 water read 60 °F, then 63, 65, 67 ... 77 °F by 09:38:58 as water began to flow past the sensor. So the 87 °F that was frozen from 17:53 was a stagnant probe, not the water temperature.
- 09:39:14.316 Jet 1 recirculate off (spa's own timer).
- 09:40:11.748 Jet 1 low, 09:40:12.469 high, 09:40:14.474 Jet 2 on, 09:40:16.354 light on, 09:40:18.677 Jet 1 off, 09:40:19.889 Jet 2 off, 09:40:21.229 light off. All presses by the owner at the panel, all accepted.
- 09:40:25.149 the owner sets the target to 100 °F (`$A7 setpoint = 100`).
- 09:40:25.425 Jet 1 low again (spa's recirculation).
- 09:41:00.233 heater Low (35 s after the setpoint change, the same lag as the 07:00 run on Dec 12).
- 09:45:26.260 heater High (filter field `C0`), 4 min 26 s after Low, as in every normal run.
- 10:18:44-10:18:47 light key sent from HA on and off; 10:18:53.646 `Key press changed nothing (#1)`. That is a false positive of the check (the on/off pair returns to the starting state), not a lockup: the status frames show the light on at 10:18:45.107 and off at 10:18:47.019.
- 10:29:03 (latest checked) heater High for 43 minutes and still on, water 81 °F (77 at 09:45, 79 at 09:50, 80 at 10:00, 81 at 10:10), mode 00, pump on, no alarms or warnings other than the false positive above.

Heating rate since the High stage began: about 4 °F in 43 minutes, 6-7 °F/h from 10:00.

**What it means.** The lockup (mode 03, no recirculation pump after a boot, 8-second High pulses, keys ignored) cleared
with a power cycle that came up with mode 01 and a normal 4 min 25 s priming, and the spa then behaved like the morning of
Dec 12. RETURN was never needed this time. The earlier power cycles at 14:13:36 and 16:53:36 did not clear it:
after both, the pump never started and the heater tripped again (Assumed: the fault was latched again each time, or the
second boot was not long enough to clear it).

**Registers.** I could not tell whether 0x06, 0x07, 0x09 and 0x1A-0x1D went back to normal after this boot. The 09:34:10
boot dump was logged at INFO, so only the frame sizes are in the log, and nothing has read registers since. The ESP quick
reads cover 0x3C onward, not 0x00-0x1D. The next `regwatch.py` run is Dec 14 06:00, or the owner can run it on demand
(read-only `$A4` reads).

## Who set DEBUG at 16:30

The Log Level select changed to DEBUG at 16:30:26 and back to INFO at 16:30:40 (14 s). HA's recorder shows both as
`select.select_option` service calls made by HA user `dc5cad3d` (the user that `regwatch.py` and the `ha_ws.py` tooling
use), with no automation context. `regwatch.py` runs from cron at 06:00 and no longer touches Log Level, so this was
an interactive tooling call, not the cron; the logs can't say which Claude session or person ran it.
The two `$G0` frames in that window are the ESP32's routine status polls (`TX: $G0,0 Status Request` at 16:30:32.544
and 16:30:38.556, which it sends when no status arrived for 5 s); DEBUG only made the raw bytes visible.

## Hypothesis: no circulation, then overheat, then latched

Marked **Assumed** unless noted.

1. (Seen) In the morning the spa ran Jet 1 low ("Recirculate Mode") from 07:00:01 and the heater ran 7 hours
   with water flowing. After the 14:13:58 and 16:54 restarts, **the pump flag never came on by itself**
   (neo-protocol.md says Jet 1 low starts about 1 s after priming ends), yet the heater started at 14:18:37 and
   16:55:16 and reached full power 4 min 25 s later both times (14:23:02, 16:59:41).
2. (Seen) Each full-power stage lasted 8 seconds and then the heater went off, and the panel showed "Heater Overheat"
   (guest report, before the second run). That is consistent with a high-limit trip on a heater with no flow (Assumed).
3. (Assumed) The pump did not start because priming never really finished: the mode byte stayed at `03`
   (priming bit set plus an unknown bit) instead of going back to `00`. The mode byte is only seen once
   (16:30), so this is unconfirmed. The HA Priming sensor went "off" at 14:18:03 and 16:54:41 only because the
   firmware tests `== 0x01`; `03` also reads as "not priming".
4. (Assumed) The physical cause may be an air lock or no flow in the pump or heater loop, matching the owner's
   idea. The guest's report that "Jet 1" produced no vigorous flow fits it. The 7-8 °F drop between 12:27 and 13:50 is explained by the cold-water top-up, so there was no early heater warning
   in the data before the 14:10 panel fault.
5. (Assumed) Registers 0x1A-0x1D (`03 08 0A FF`) may be an error history, and one of the codes may be the overheat.
   The Dec 4 lockup had the same bytes without any reported overheat message, so this is unproven.
6. What "Heater Overheat, press RETURN to exit" requires is **not documented in this repo** and I did not look it
   up online. On many spas a high-limit fault is latched until it is cleared on the panel or by a power reset, so
   RETURN doing nothing and the breaker reset only giving one more 5-minute heater run (14:18 and 16:55 both re-tripped)
   is consistent with a latch that comes back as soon as the heater sees no flow. This is general knowledge, not
   confirmed for the NEO.

## Why the firmware did not show it

- The priming flag test `== 0x01` hid mode `03` (see the byte-vs-bit audit in the project thread).
- The Priming Stuck alarm was removed from the firmware source on 2026-12-13 (not yet flashed): priming is a timer, so
  "stuck" was not a useful state. It could not have fired for mode `03` anyway.
- The Heating Without Pump alarm did not exist in the 12-11 firmware. It was added by the 17:40 build and installed
  at 17:53, after both unflowed heater runs. It would have fired at about 14:19:37, 60 s into the first run.
- The ESP32 never decodes error text: overheat appeared only on the panel.
- The hourly recirculation test treated the spa as idle, so from 18:00 it kept sending Jet 1 keys.
- HA showed "heating" because the climate hvac_action is a virtual thermostat; see below.

## What the alert said (register check, Dec 13 06:00)

`regwatch.log`, 2026-12-13 06:00 (baseline 2026-12-04 12:47):

```
Unexpected changes (unknown registers): 0x06: 00 -> 01, 0x07: 00 -> 01, 0x09: 01 -> 00,
  0x1A: FF -> 03, 0x1B: FF -> 08, 0x1C: 08 -> 0A, 0x1D: 02 -> FF
Setting/counter changes: 0x43 (counter), 0x5E: 5A -> 3C (setpoint), 0x86: 03 -> 00 (panel lock), 0x96 (date)
```

The setting/counter changes are normal (setpoint now 60 °F, counter and date advance). The seven unknown
registers are the problem.

## It is the same signature as the 2026-12-04 panel lockup

the local notes `panel-lockup-2026-12-04.md` (not in git) recorded the same seven registers changing during the Dec 4 lockup:

| Reg | Normal (baseline, daily checks Dec 5 to Dec 12) | Dec 4 lockup read | Dec 13 06:00 |
|---|---|---|---|
| 0x06 | `00` | `01` | `01` |
| 0x07 | `00` | `01` | `01` |
| 0x09 | `01` | `00` | `00` |
| 0x1A-0x1D | `FF FF 08 02` | `03 08 0A FF` | `03 08 0A FF` |

The values are byte-for-byte identical to the Dec 4 "locked / misbehaving" read.

## Timeline of the registers

| When | Register state | Evidence |
|---|---|---|
| Dec 5 to Dec 12 06:00 | normal | `regwatch.log`: "Unexpected changes: none" every day |
| Dec 12 14:10-14:11 | **normal** (`...0000000101`, `FFFF0802`) | on-demand dump `haywire-20261212-141020.json`; ESP log `Register read 00/14` at 14:11:44 |
| Dec 12 ~14:10 | top panel went haywire | reported by the owner; registers were still normal at this point |
| Dec 12 14:13-14:14 | spa power cycle ("Spa boot dump: spa restarted", priming until 14:18:03) | ESP log, HA `Last Spa Boot` |
| Dec 12 14:43:58 | **signature present** | `postreboot-20261212-144347.json` and ESP log `Register read 00: 02000000000001010100`, `Register read 14: ...03080AFF` |
| Dec 12 16:54 | second spa power cycle (priming ended after about a minute) | ESP log, HA `Last Spa Boot` 23:54:35 UTC |
| Dec 13 06:00 | **signature still present** | `2026-12-13.json` |

So the registers were normal while the panel was misbehaving, and the signature appeared during or after the
14:14 power cycle (the only reads in between are the 14:11 one before it and the 14:43 one after it; the boot dump
content at 14:14 is not logged). It then survived the 16:54 power cycle. Only the daily check reads the registers
between those two points, so I can't say whether the 16:54 cycle changed them and they came back.

## State of the spa while the signature is present

- 16:30 (DEBUG window): the `$G0` mode byte was `03`, not `00`. That is the PRIME bit (bit 0) plus bit 1, which
  has never been seen otherwise (neo-protocol.md lists `00`, `01`, `50`). The firmware sets `priming` only when
  the mode byte is exactly `01` (esphome-neo-core.yaml, `id(priming) = (v == 0x01)`), so HA's Priming sensor
  read "off" for it. Raw frames: `RX: $G0,0,03,00,00,10,5A,00` at 16:30:32.723 and 16:30:38.675. No other raw
  `$G0` lines exist for the period (INFO level logs only changes), so the mode byte since 16:30 is unknown.
- Heater: reported off in the status frames from 14:23:10 to 16:54 and from 16:59:49 to now (the Heater text
  sensor logs once a minute; 151 "Off" lines in the first window, none other). Only two 8-second "high" pulses
  occurred (14:23:02 and 16:59:41).
- Panel lock register 0x86 reads `00` (Off) in all of these reads, so the lock setting itself is not set.
- Key presses via the ESP32 changed nothing from about 17:03 (17:57 "Key press changed nothing #1", 18:00 #2,
  Commands Ignored on at 18:00:06, Hourly Recirculation Failure on at 18:00:10, Temp Stuck on at 18:23:05).
- Water temperature frozen at 87.0 °F from 17:53 to the time of writing (07:56 next day).

## All registers that differ from the Dec 4 baseline (Dec 13 06:00)

| Reg | Baseline | Dec 13 | Meaning (neo-protocol.md) | Verdict |
|---|---|---|---|---|
| 0x06, 0x07 | `00` | `01` | unknown, possibly lock flags (see the lockup notes) | **Unexplained** |
| 0x09 | `01` | `00` | unknown, possibly an "enabled" flag | **Unexplained** |
| 0x1A-0x1D | `FF FF 08 02` | `03 08 0A FF` | unknown, possibly an error-code history | **Unexplained** |
| 0x43 | `4E` | `C0` | boot/counter byte | expected (it counts) |
| 0x5E | `5A` (90) | `3C` (60 °F) | setpoint | expected: set to 60 at 17:18 |
| 0x86 | `03` (menu lock) | `00` | panel lock setting | expected (baseline was taken with a lock on; Off since Dec 5) |
| 0x96 | `04` | `13` | date | expected |

Filter cycle registers (0x62, 0x67, 0x6C, 0x71, the lengths) read `01 01 01 01` on Dec 10 to Dec 12 06:00 and
`02 02 00 00` from 14:43 on Dec 12, which equals the baseline and is what the ESP shows now (FC1 and FC2 120 min,
FC3 and FC4 0). Those are settings, changed between the 14:11 and 14:43 reads, so they are not part of the alert.
Dec 12 14:10 (haywire) still had setpoint `64` (100 °F); `64` also at 14:43; `3C` at 06:00 Dec 13.

## ESP32 reboot at 13:43:44 (while HA was down)

- **Not caused by HA being down (Assumed, good evidence).** ESPHome reboots a device that has no API client for
  `api: reboot_timeout` (default 15 min) and no WiFi for `wifi: reboot_timeout` (default 15 min). This firmware sets
  neither (no `reboot_timeout` anywhere in the YAMLs), so the defaults apply. But a 15-minute API timeout would have
  fired at about 12:43, 15 minutes after HA went down at 12:28, not 75 minutes later. The capture client on myserver was
  already gone from 10:35, so it did not keep the ESP "attached" either.
- **Other ESPHome devices rebooted at the same time.** From their uptime sensors in HA: Living Room heat pump
  booted about 13:44:48 MT and Master Bedroom heat pump about 13:44:44 MT, within a minute of the hot tub ESP32
  (13:43:44). A reboot of three unrelated devices within about 1 minute points at a cabin-wide cause (power or
  WiFi/network drop), not at anything specific to the hot tub or to HA being down.
- Likely candidate (Assumed): a network or WiFi interruption starting about 13:28-13:29 (owner was working on the
  Tailscale problem) that lasted past the 15-minute WiFi timeout, so all the devices rebooted together once it ran out.
  The Pi came back at 13:55:42. I have no log of the ESP before it rebooted (the capture had a hole until 13:56:24)
  and no reset reason is logged, so this stays unconfirmed.
- **ESP32 power:** per the owner the ESP32 is powered from JP18 (spa power), so it reboots when the spa power is cycled
  (14:13:36 and 16:53:36). It booted first both times: 14:13:36 vs spa boot dump 14:14:15 (about 39 s), and 16:53:36 vs
  16:54:35 (about 59 s), as the controller takes longer to boot than the ESP32. CLAUDE.md said the ESP32 ran from
  a USB-C adapter; corrected 2026-12-15. A JP18-powered ESP32 rebooting at 13:43:44 with no spa boot is odd; the
  heat pump reboots at the same time suggest a power or network event at the cabin, not confirmed.
- **Effect on the spa: none seen.** "Last Spa Boot" stayed at Dec 5 until 14:13:59, and the heater and Recirculate Mode
  states were unchanged afterward. The only side effect of an ESP32 reboot is that the Log Level select returns to INFO.

## Why HA showed "heating"

HA's climate "hvac_action" is a virtual thermostat (ESPHome `thermostat` platform): it reads "heating" whenever the
water is below the setpoint in heat mode, regardless of the heater. It showed "heating" for the whole 14:23-16:54
stall while the heater bits were clear. Heater signals are decoded from `$G0` field 5 bit 7 (low) and field 7
bit 7 (high); the Filter field log line masks bit 7, so only the 0x40 pulse is visible in it.

## Speculation: what could encode Heater Overheat

Everything here is a guess. "Confidence" is mine. Nothing was provoked or sent to the spa.

What we know first:
- In the fault state (observed 16:30:32, 09:32:25, 09:33:43) the only `$G0` field that differed from normal was the
  mode byte: `03` instead of `00`. Pumps, acc, heat (`10`) and filter fields were all normal-looking.
- The register signature (0x06/0x07 = 01, 0x09 = 00, 0x1A-0x1D = `03 08 0A FF`) was normal at 14:10-14:11, present at
  14:43:58, and still present at 06:00 Dec 13. The heater's first trip was at 14:23:10 and the second at 16:59:49.
- On Dec 4 the same two patterns appeared: `03 08 0A FF` when the panel misbehaved and `FF FF 08 02` when normal.

| Candidate | Evidence for | Evidence against | Safe test |
|---|---|---|---|
| Mode byte bit 1 (0x02) = fault / overheat lockout flag | Present in the fault state only; the same state that ignored keys and kept the pump off; went away with the power cycle (03 -> 01 -> 00). Confidence: medium | Only 3 observation points, all in the stuck period, none at the moment of a trip; the priming bit (0x01) stayed set with it, which means "priming" is not a clean meaning for the pair | Log each mode-byte change at INFO (already in the firmware); watch the next fault. Do not provoke one |
| Registers 0x06 and 0x07 = 01 and 0x09 = 00 as a latched-fault set | Appeared between 14:14 and 14:43, a window that contains the first trip (14:23:10), and they were not there at 14:10 when the panel was already haywire; flipped together in opposite polarity, which looks like a fault set / enabled cleared pattern; same on Dec 4. Confidence: medium | They survived the 16:54 power cycle (unless the 16:59:49 trip set them again, not known); on Dec 4 they survived three power cycles before clearing at the 11:47 boot with JP18 unplugged | Read 0x00-0x1D now with the normal read-only `$A4` reads (`regwatch.py` on demand): if they are back to `00 00 .. 01 .. FF FF 08 02`, they track the fault; if still set, they are a history or a flag that needs a different reset |
| Registers 0x1A-0x1D as an error-code history (`03 08 0A FF`: codes 3, 8, 10) | Position next to the other flags; a list ending in `FF` looks like a short code list. Confidence: low | It would grow, but the baseline `FF FF 08 02` disappears instead of being appended to, and the same two fixed patterns appear on Dec 4 and Dec 12, so it looks more like a fixed state than a log | Same register read; log `0x1A-0x1D` changes at INFO |
| `$G5` or `$G3` replies (always `00` so far) as status/fault words | Their meaning is unknown and they are cheap read requests the app uses. Confidence: low | They were only ever seen when the app or WiFi module polled; nothing was logged for them in the fault state | The ESP could request `$G3,0`/`$G5,0` and log the replies at INFO; read-only, normal state first to get a baseline |
| Heat byte (`10`) bit 4, bits 5 and 3-1; acc bits 5-0; filter bit 2; pumps bits 7-2 | Never decoded | In the fault frames at 16:30 the values were heat `10`, acc `00`, filter `00`, pumps `00`, i.e. identical to the normal values, so none of them held a fault state (at least in the stuck period) | Log any change in bits outside the known masks at INFO, so a bit that flips at the moment of a trip is caught |
| Filter field bit 6 (0x40, "heater going to full power") | It was set for the 8 s of each trip High pulse | It also appears in normal runs (about 40 s); it dropped together with High both times, so it follows the heater, not a fault | None needed |

Public protocol knowledge (unverified, from memory): other spa controllers (e.g. Balboa-style) report overheat and
sensor faults as numbered codes in a fault log with a count and a code per entry, usually shown on the panel as a short
code or text. I do not remember Waterway NEO's numbering, and this tub uses a different ASCII protocol, so I cannot map 3,
8 or 10 (0x0A) to "Heater Overheat". The owner could look on the panel for a fault-log or diagnostics screen while a fault is shown
and compare it with the registers.

**Best current guess (low to medium confidence):** the controller latched a fault when the heater tripped on over-temperature
(no circulation after the restart), set mode bit 1 and registers 0x06/0x07/0x09 and 0x1A-0x1D to a fault state, and stayed in
the "priming" flag so the pump never started. A longer power-off reset it this morning. The register read above is the
cheapest next step that can confirm or refute it.

## Registers 0x06-0x1D: decoding attempts (speculation, 2026-12-13)

### On-demand read, 2026-12-13 10:41 MT (read-only `$A4` reads of 0x00, 0x0A, 0x14)

Raw log lines: `Register read 00: 02000000000000000101`, `0A: 000000FFFFFF0001FFFF`, `14: FFFFFFFFFFFFFFFF0802`. Saved as `captures/registers/ondemand-20261213-read.json`.

**Result: the signature is gone. All 30 bytes equal the Dec 4 baseline.**

| Reg | Dec 4 baseline (12:47) | Dec 12 06:00 | Dec 12 14:10 (before the 14:13 power cycle) | Dec 12 14:43 | Dec 13 06:00 | **Dec 13 10:41** |
|---|---|---|---|---|---|---|
| 0x06 | 00 | 00 | 00 | 01 | 01 | **00** |
| 0x07 | 00 | 00 | 00 | 01 | 01 | **00** |
| 0x08 | 01 | 01 | 01 | 01 | 01 | **01** |
| 0x09 | 01 | 01 | 01 | 00 | 00 | **01** |
| 0x1A-0x1D | FF FF 08 02 | same | same | 03 08 0A FF | 03 08 0A FF | **FF FF 08 02** |

Everything else in 0x00-0x1D (0x00 = 02, 0x0A-0x0C = 00, 0x0D-0x0F = FF, 0x10/0x11 = 00 01, 0x12-0x19 = FF) was identical in all six reads.

What this shows:
- The signature was absent at 14:10-14:11, present at 14:43 (after the 14:23:10 heater trip) and still present at 06:00, including across the 16:54 power cycle and the 16:59 trip. It is cleared at 10:41, after the 09:34 power cycle, with no trip since.
- So a power cycle alone does **not** clear it (it survived 16:54), but a power cycle with no new trip leaves it clear. Consistent with "set by the trip/stuck state, re-set while the fault recurs, not saved across power-ups". The 09:34 boot dump logged only frame sizes, so the exact moment it cleared lies between 06:00 and 10:41 (almost certainly the 09:34 power-up).
- The bytes returned to exactly the old values, including `08 02` in 0x1C/0x1D. A fault log written to EEPROM would keep its entries. These bytes are therefore live state (RAM or a recomputed status), not a permanent history.

### Byte table

| Reg | Normal | Fault state | Hex/Dec | ASCII | BCD valid? |
|---|---|---|---|---|---|
| 0x06 | 00 | 01 | 01 / 1 | control char | yes (1) |
| 0x07 | 00 | 01 | 01 / 1 | control char | yes (1) |
| 0x09 | 01 | 00 | 00 / 0 | NUL | yes (0) |
| 0x1A | FF | 03 | 03 / 3 | control char | yes (3) |
| 0x1B | FF | 08 | 08 / 8 | backspace | yes (8) |
| 0x1C | 08 | 0A | 0A / 10 | line feed | **no** (A is not a BCD digit) |
| 0x1D | 02 | FF | FF / 255 | n/a | **no** |

### Ranked interpretations

1. **Live fault/status state, written when the heater trips (about 55%).** Reasons: it appeared only after the trip, it survives a power cycle only while the condition recurs, and it returns to the old values. 0x06/0x07 = 01 and 0x09 = 00 look like "flag set, enable cleared" (0x09 inverted, as if "heater allowed" went from 1 to 0).
2. **0x1A-0x1D is a short list of codes, FF = empty slot (about 35%).** FF is the usual erased/unused byte, and 0x0D-0x0F and 0x12-0x19 are FF too, so the area looks like unused or empty slots. A list of 3, 8, 10 could be fault codes; the normal `08 02` would then be two "old" entries that the fault state replaces. Against this: the old `08 02` came back unchanged, which a plain history does not do.
3. **Bitmask rows (about 10%).** `0A = 08 | 02` and `03 = 01 | 02`, and `08` and `02` are the old values, so 0x1C could be an OR of the old flags. This may be coincidence (three small numbers share bits easily). I would not rely on it.

### What it is probably not

- **Text or an acronym:** the bytes (01 01 00, 03 08 0A FF) are control characters; no ASCII reading is plausible.
- **BCD time stamps or dates:** 0A and FF are invalid BCD. Read as hex hh:mm, 08:02 is a valid time (the normal bytes!) but 03:08 / 0A:FF are not both valid, and 14:23 (the trip) would be 0E 17. Read as dates: 08 02 = 8 Feb or 2 Aug, 03 08 0A = 3 Aug 2010 or "3/8/10". The spa's own date register (0x96-0x98) is `dd mm yy`, e.g. `04 12 26`, which does not match this layout. Dec 12 = 0C, not seen.
- **Schedule or limit tables:** the filter cycles are in 0x5F-0x72 (09:00/12:00/15:00/18:00 set on Dec 9), silent time in 0x54-0x58, and none of those bytes changed. 0x06-0x1D did not change on Dec 9, only on trips, so it is not configuration.
- **Timestamps or durations of the heater run:** the trip (14:23:02-14:23:10, 8 s at full power) is 0E 17 / 08 in hex, and the lead-in 4 min 25 s is 04 19; none of those values appear.
- **Version, serial or date strings:** unchanged across all reads except at faults.

### Key takeaways

- The registers track the fault condition; they are not a permanent log and not configuration.
- Confidence that 0x06/0x07/0x09 are a fault/lock flag set: medium. Which bit means "Heater Overheat" specifically: low. The `$G0` mode byte bit 1 is still the better single-bit candidate (see the section above).
- Next test (needs a provoked fault, not recommended): read 0x00-0x1D while the panel shows the overheat message. We already have that state (Dec 12 14:43 and Dec 13 06:00).

## Firmware and docs changes made from this analysis (2026-12-13, not flashed)

- New binary sensor "Heater Overheat (Probable)" (problem class) = `$G0` mode byte bit 0x02, independent of priming; WARN log when it sets, INFO when it clears. Needs a flash.
- `neo-protocol.md`: mode bit 1 documented as OVHT (probable); 0x06, 0x07, 0x09 and 0x1A-0x1D documented as "unknown, but indicative of Heater Overheat".
- New "Unknown Status Bits" binary sensor (learn mode): any undocumented `$G0` bit raises it for 60 s and is logged at WARN. See the `$G0` filter section of `neo-protocol.md`.
- Home Assistant alert: one line to add to the `htf` list in `custom_templates/cabin_problems.jinja`; not applied.

## Fault log, reset to defaults or corrupt memory?

- **Not corrupt memory or a reset to defaults:** every other setting (schedules, heat mode, units, language,
  clock format, silent time, filter cycles, no-heat) reads exactly as the owner configured it. A reset would have changed
  them, and a corruption would not look the same on two separate days.
- **Plausibly a controller state or fault record:** same seven bytes, same values, on Dec 4 and Dec 12, each time
  after the panel misbehaved and the spa was power cycled. 0x1A-0x1D being a short list ending in `FF` fits an
  error history, but that is a guess.
- **Link to mode `03` and the heater:** on Dec 4 the panel lock and mode behaviour were also odd (see 2.9). Here the
  controller reports mode `03` (PRIME plus an unknown bit), keeps the heater off, ignores keys and reports a frozen
  water temperature. These all fit a controller stuck in a start-up/fault state, but no capture shows the cause.
  The signature appears to follow the 14:14 power cycle rather than cause the panel fault, because the 14:10 dump
  was clean.

## What it might be (speculation, not verified)

- The same state appeared on Dec 4 after the panel misbehaved and the spa was power-cycled, and the panel was
  working again by the 12:00 read that day (the lockup notes, steps 7-8, after a boot with JP18 unplugged and then one
  at 11:47). What actually cleared it on Dec 4 is not known.
- Two occurrences with an identical signature and both preceded by panel misbehaviour point at the spa controller
  or panel board, not at the ESP32 or HA. The ESP32 never writes 0x00-0x1D (checked in the firmware and the Dec 4
  analysis), and `regwatch.py` only sends `$A4` reads.
- 0x1A-0x1D may be a short history of error codes (`03 08 0A` appended to the older `08 02`, with `FF` as the end
  marker), 0x06/0x07 a locked flag. Both are guesses from the pattern.

## Open items

- Find out which key or sequence ends the state (the web claim that RETURN on the panel ends priming is not
  confirmed here: the repo has no RETURN key code, see neo-protocol.md `<mode>` bit 0).
- Done in the source (2026-12-13, **not flashed yet**): Priming now tests bit 0 (`v & 0x01`), Serenity tests
  `(v & 0x50) == 0x50`, every mode-byte change is logged at INFO as `RX: Mode byte 00 -> 03` (WARN if a bit outside
  0x51 is set), and the Priming Stuck sensor is removed.
- Make `regwatch.py` also read the registers after a spa boot so the exact time the signature appears is recorded.
- Filter-cycle day-mask (`$T9`) format is not settled; the owner to work with Claude to settle it (T9 from the ESP is unreliable; the read-back currently does not compare it). Reminder set for about Dec 24.

## Build (2026-12-14)

Validate: `sudo /usr/bin/docker exec esphome esphome config /config/esphome-neo-spa.yaml`
Compile: `sudo /usr/bin/docker exec esphome esphome compile /config/esphome-neo-spa.yaml`
Both succeeded (ESPHome 2026.10.2). Not flashed; the owner presses Install.

## Heater/pump correlation (2026-12-14)

Source: capture logs Dec 5-14 (INFO logs show changes only; full `$G0` frames exist only for Dec 12-14, so
Dec 5-11 temps are "last value seen"). Times MT. Script output was checked by hand only for the cases below.

- **No case found where the spa started the circulation pump by itself because water was below the setpoint.**
  Every pump start in the logs is a filter cycle, the spa's 60 s mandatory recirculation (every 4 h, runs that
  fall in Silent Time are missing), an ESP hourly run (Dec 13-14), or a key press (panel, app, ESP). Dec 5-8
  60 s runs (04:30, 08:30 ...) were mis-labelled "filter cycle 4" in the old decoder; they are mandatory runs.
- **The mandatory run is the spa's temperature check.** If the reading is low enough, the heater starts about
  35 s after the pump and the pump keeps running until the water is at target:
  Dec 9 04:31 (47F vs 60F) heater low 33 s, run 49 min; Dec 10 08:31 (48F) and Dec 11 08:31 (47F) heater 35-36 s,
  runs 89 min; Dec 13 17:35 (92F vs 100F) and 21:35 (85F vs 100F) heater 35 s, runs 38 min.
  With a deficit of 0-2F (58-60F vs 60F: Dec 9-11 16:31 and 20:31, filter cycles at 58F) the run was 60 s and no
  heater. Deficit between 2F and 8F: not seen. Dec 7 04:30 (51F vs 60F) and Dec 8 04:30 (49F) also got no heater
  in a 60 s run; unexplained (heater or Silent/No Heat window on the then-wrong clock, not checked).
- **Pump off, water cooling, display frozen:** every pump-off stretch of 1 h or more shows 0-1 temperature
  changes (the one is right after the pump stops), e.g. Dec 6 16:31 -> Dec 7 04:30 12 h, 74F -> 51F at the next
  pump start; Dec 9 20:32 -> Dec 10 08:31 12 h, 60F -> 48F; Dec 13 22:12 -> Dec 14 07:31 9 h, 100F -> 69F (first
  reading, plumbing) / 92F (water). The board only measures while the pump runs.
- **Silent Time (23:00-08:00):** since the clock fix on Dec 9 no pump start in that window except manual ones
  (Dec 12 07:00 and Dec 14 07:31 were both inside it; the second was your key press, the first not checked). The ESP's 30 s hourly run is too short for the heater
  (lag about 35 s): Dec 13 15:00-17:00 runs reached 90-94F, no heater.
- **Caveat (owner, 2026-12-14):** Dec 12-14 were the overheat incident and its troubleshooting (spa reboot 09:34 on Dec 13, setpoint changed 60 -> 100, many manual key presses), so those days are poor evidence of normal behaviour. Clean data is only Dec 9-11, at a setpoint of 60F (a cold tub), and the pipe-flush reading at each pump start overstates the real deficit. There is no clean data yet for a tub held at 100F.
- **Confidence:** pump starts and heater lag high; the spa-never-starts-itself conclusion medium (INFO logs,
  Dec 5-11 only changes); thresholds low (few cases).

## Recommended next steps (not done)

1. Have a guest or the owner press RETURN at the panel and watch the ESP log for a mode-byte change. Set Log Level to
   DEBUG first so the `$G0` lines are captured.
2. Check the pump and heater loop for an air lock: water level, filter, and bleeding air at the pump union with
   the breaker off. The owner to decide; safety first with the breaker.
3. Retry after clearing; watch the first heater run through its full-power stage with the pump flag visible.
4. Firmware: flash the build with the bit tests and the mode-byte log (see Open items), so the next fault shows the
   mode byte at INFO without DEBUG.
