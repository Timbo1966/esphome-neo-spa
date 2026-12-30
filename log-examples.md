# Log message examples

One example of every log message. Numbers, names and frames are made up but follow the real format.
Tag `spa` unless shown. `[I]` = INFO, `[W]` = WARN, `[D]` = DEBUG. DEBUG shows everything INFO shows, plus the lines in part 2.
`${...}` values are filled in from the substitutions.

## Part 1: INFO level (and WARN)

### Start-up and settings
```
[W][spa] Listen Only Mode is ON: nothing will be transmitted
[W][spa] Listen Only Mode turned ON: nothing will be transmitted
[W][spa] Listen Only Mode turned OFF: normal transmitting resumes
[W][spa] Learning Mode is ON: commands are ignored (status polling only)
[I][spa] Learning Mode is OFF
[I][spa] Wait for priming: On
[I][spa] Priming: sending only status polls until priming ends   (Wait on, while priming)
[I][spa] Priming has ended   (at the real end of priming; the Clock Set Delay counts from here)
[I][spa] Clock sync: Off
[I][spa] Simulate WiFi module: Off
[I][spa] Answered the controller's WiFi module probe ($F2,0,6E), Simulate WiFi Module is on   (once per probe, only when the switch is on)
[I][spa] Units not learned yet: assuming Fahrenheit until the spa's units register is seen
[I][spa] Log level: INFO
[I][spa] Controller is probing again, so the spa rebooted: ESP32 stays quiet until it finishes   (only if the ESP32 stayed up)
[I][spa] Controller sent 5 $F2 probes, last one 10 s ago: ESP32 starting to talk
[I][spa] Clock updates allowed: priming ended 60 s ago (Clock Set Delay 60 s)
[I][spa] Spa clock is wrong, not setting it yet: waiting for the Clock Set Delay after priming
[I][spa] ESP32-only restart: ESP32 starting to talk   (no probes: the spa was already running)
[I][spa] Log level set to DEBUG
[I][spa] Boot record, 14 events in the first 3 min (ESP32 up 41.3 s now), times are seconds since power-up:
[I][spa]   BOOT +28.1 s: ESP32 started
[I][spa]   BOOT +55.0 s: First frame from the spa ($G2,0,...)
[I][spa]   BOOT +62.4 s: Mode byte 00 -> 01 (priming started)
```

### Sending (our commands)
```
[I][spa] Setting temperature to 95F ($S3,0,5F)
[I][spa] Setting Jet 1 to high, press 1 ($A0,0,00)
[I][spa] Writing Setpoint = 103F (reg 0x5E)
[I][spa] Thermostat Off is not supported by the spa; staying on Heat
[W][spa] Jet 1: unexpected state 7, nothing pressed
[W][spa] Jet 1: target state 2 not reached after 3 presses (now 1)
[W][spa] Read queue full, dropping: Reading setpoint (reg 0x5E)
[W][spa] Send queue full, dropping: Setting temperature to 95F
[W][spa] send_frame: bad frame 'hello'
[W][spa] write_registers: bad data 'zz'
[W][spa] set_filter_cycle: cycle 1-4
[W][spa] No time yet
```

### Confirming changes
```
[W][spa] Key press changed nothing (#2 in a row)
[I][spa] Change confirmed: setpoint = 95F (reg 0x5E)
[W][spa] Change NOT confirmed: setpoint expected 95F, spa has 103F (reg 0x5E)
[W][spa] Change NOT confirmed: setpoint expected 95F, no reply from the spa (reg 0x5E)
```

### Register reads
```
[I][spa] Starting register load (37 reads)
[I][spa] Completed register load: 37 of 37 reads answered
[I][spa] Register read 0x5E: 67000000000000000000
[W][spa] Register read 0x5E: no reply in 1500 ms (2 timeouts since start-up)
[W][spa] Register read reply dropped (unexpected register, 1 dropped since start-up): $A7,0,5E,...
[I][spa] Units learned from the spa: F (saved to flash)
[I][spa] Units from the spa (C) differ from the saved ones (F): using the spa's
```

### Receiving (the spa's frames)
```
[I][spa] Status update: Temp is 100.0F ($G0,0,00,00,00,10,64,00)
[I][spa] Status update: Jet 1 is high, Heater is High ($G0,0,00,01,00,90,64,80)
[I][spa] Recd $A7 Announcement: Setpoint = 103F (0x5E)
[I][spa] Recd $A7 Announcement: Filter 1 days = 2A (0x5F)
[I][spa] Recd $A7 Announcement: Timeouts = 0F, 23, 1E, 2A (0x46 - 0x49)
[I][spa] Recd $A7 Announcement: Boot dump (0x32 - 0x3B)
[I][spa] Recd $A7 Announcement: WiFi module present (0x7E)
[I][spa] Recd $A7 Announcement: Setpoint 102F -> 103F (0x5E)   (a register that is new or changed gets this line instead of the frame line)
[I][spa]   Reg 0x5D: Heat Mode Normal -> Economy   (from a $A4 read; first value of a register: "  Reg 0x59: Energy Interval = 15 min")
[W][spa] Spa restarted. Boot dump recd.
[W][spa] Heater Overheat
[W][spa] Heater Overheat (cleared)
[W][spa] Unknown status bits SET: field 5 = 0x14, field 4 = 0x02
[I][spa] Unknown status bits gone from field 4: field 5 = 0x14 still set
[I][spa] Unknown status bits gone: all clear
[I][spa] Spa clock is +2 s from Home Assistant's clock (was +61 s)
[I][spa] Spa clock is not set. Setting it now ($S6,1,D,26,12,28,W,0,T,17,02,01)
[I][spa] Successfully set spa clock
[I][spa] Spa clock is +75 s off. Setting it now ($S6,1,D,26,12,28,W,0,T,17,02,01)
[W][spa] Spa clock still wrong after 3 sets: waiting for the next poll
[W][spa] Corrupt frame discarded (#3, 24 bytes): 24 47 30 2C 30 2C 30 30 2C 30 31 2C 80 FF 30 30 2C 31 30 2C 36 34 2C 30 |$G0,0,00,01,..00,10,64,0|
[W][spa] Unknown message (#1): $Z9,1,2,!,AA,55
[W][spa] Partial frame dropped (#1): $G0,0,00,00
[I][spa] Spa is talking again
[W][spa] No frames from the spa for 60 s: Bus Active off, every value keeps its last reading; Last Update Age shows how old it is
```

### Features and alarms (ON line, then the cleared line)
```
[I][spa] Filter change recorded for 2026-12-28
[W][spa] Change Filter Now: HA time is not synced yet, nothing changed
[W][spa] Filter Change Required stays unknown: Filter Last Changed has never been set (press Change Filter Now)
[I][spa] No Heat Time starting
[I][spa] No Heat Time ending
[I][spa] Silent Time starting
[I][spa] Silent Time ending
[W][spa] Recirculation Failure ON: no pump for 300 s (filter cycle 1, Energy Interval run no)
[I][spa] Recirculation Failure cleared
[W][spa] Freeze Warning ON: water reads 38.0 F (below 40 F)
[I][spa] Freeze Warning cleared: water reads 42.0 F (at or above 42 F)
[W][spa] High Water Temperature ON: water reads 108.0 F (above 106 F)
[I][spa] High Water Temperature cleared: water reads 104.0 F
[W][spa] Commands Ignored ON: 3 key presses in a row changed nothing
[I][spa] Commands Ignored cleared
[W][spa] Filter Cycle Failure ON: a filter cycle is scheduled now but the spa shows none (300 s)
[I][spa] Filter Cycle Failure cleared
[W][spa] Spa Offline ON (no frames for 60 s)
[I][spa] Spa Offline cleared
```

### Pipe freeze (pipe_freeze.yaml)
```
[W][spa] Pipe freeze protection: no pipe temperature from Home Assistant (sensor.pipe_temp); not protecting
[I][spa] Pipe freeze protection: pipe temperature is back (41.0 F)
[I][spa] Pipe freeze protection: pipes 33.0 F < 35 F, starting Jet 1 low
```

### Learning Mode (tag `learn`)
```
[I][learn] LEARNING MODE ON: sending no commands (status polling only), logging status changes. Press panel buttons now.
[I][learn] Status format is: <type>,<constant>,<F1>,<F2>,<F3>,<F4>,<F5>,<F6>   Ex: "$G0,0,00,01,00,10,64,00"
[I][learn] Announcement format is: "<type>,<constant>,<count>,<register>,<data>"  Ex: $A7,0,01,95,00  (hex)
[I][learn] LEARN MODE: Start from a clean slate: setpoint well below current water temp, all pumps, recirculation and light off, no filter cycle running.
[W][learn] LEARN MODE: Clean slate not met: pump running
[I][learn] Recd Status Msg: $G0,0,00,01,00,10,64,00
[I][learn] Recd Status Msg: $G0,0,00,02,00,10,64,00
[I][learn] Change in $G0 status: Field 2 changed from 01 to 02. Bits changed: 0x03
[I][learn] Recd $A7 Msg: $A7,0,01,5E,67
[I][learn] Change in $A7 announcement: Reg 0x5E changed from 66 to 67. Bits changed: 0x01
[I][learn] LEARNING MODE OFF: normal polling resumes
```

### Entity state lines (ESPHome adds these itself, tag per component)
```
[D][sensor:...] 'Hot Tub Temperature': Sending state 100.00000 °F with 1 decimals of accuracy
[D][binary_sensor:...] 'Heater Overheat Alert': Sending state ON
```
These come from the entities, not our code. They appear at DEBUG only unless the platform logs them at INFO.

## Part 2: DEBUG level (extra lines, plus all of part 1)

```
[D][spa] RX: $G0,0,00,00,00,10,64,00,!,AA,55 | Temp:100.0F Heater:Off Pump 1:Off Pump 2:Off Light:Off Priming:No Overheat:no
[D][spa] RX: $G0,0,16,00,00,90,64,C0,!,AA,55 | Temp:100.0F Heater:High Pump 1:Off ... Priming:No Overheat:yes | Unknown bits: Mode 04 10 (Temp changed to 100.0F)
[D][spa] RX: $G2,0,2026,12,28,08,14,57,1,!,AA,55 | Spa clock 2026-12-28 08:14:57 Monday
[D][spa] RX: $A7,0,5E,67,!,AA,55 | Recd $A7 Announcement: Setpoint = 103F (0x5E) (setpoint changed)
[D][spa] TX: $G0,0,!,AA,55 | Requesting status
[D][spa] TX: $S3,0,5F,!,AA,55 | Setting temperature to 95F
[D][spa] TX: $A0,0,00,!,AA,55 | Setting Jet 1 to high, press 1
[I][spa] Stats: rx=1204 bad=0 unknown=0 tx=311 queued=0 reads queued=0 read timeouts=0 replies dropped=0
```
Notes:
- At DEBUG, the TX line replaces the INFO "Setting ... ($frame)" line, and the RX line replaces "Status update". Both keep the `RX:`/`TX:` prefix.
- Routine polls (`$G0` requests, `$G2` replies) show only at DEBUG.
- The Stats line is every 60 s at DEBUG.
- Examples in this file are written from the source, not captured from the spa. Exact wording of decoded text comes from `neo_frame_text.h`.
