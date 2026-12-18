# Waterway NEO 1500 RS-485 protocol

> **Development work in progress.** This document is updated as the protocol is worked out; some details are still unconfirmed (see the confidence labels and section 3).

CalSpas tub, Waterway NEO 1500 controller. Combined reference, updated 2026-12-16. The RJ-45 topside panel cable is covered separately in [neo-top-panel.md](neo-top-panel.md).

"ESP32" below means our board (an M5Stack AtomS3 Lite, ESP32-S3) running ESPHome. "WiFi module" means the Waterway WiFi module 775-0504.

**Confidence labels**

| Label | Meaning |
|---|---|
| **Confirmed (ESP32)** | We sent it and the controller's reply proved it worked. |
| **Confirmed (app)** | The Waterway app sent it through the WiFi module and the controller answered (Nov 12 tcpdumps `captures/neo1-4.pcap`, Nov 30 Y-cable log). Not yet sent by us. |
| **Confirmed (panel)** | Seen on the RJ-45 panel cable when a panel button was pressed. |
| **Inferred** | Fits every log so far, not tested directly. |
| **Unknown** | Seen, meaning not worked out. |

Examples use Wednesday 2 December 2026, 9:15 PM.

---

## 1. Common to all buses

### 1.1 Electrical

| Property | Value |
|---|---|
| Signalling | RS-485, half duplex, A/B pair + ground |
| Serial | 9600 baud, 8N1 (parity sweep 2026-11-30: None = clean, Even/Odd = all errors) |
| Transceiver | 3.3 V with a direction pin driven by the ESP32 (MAX3485 class). Not 5 V MAX485. |

**A/B polarity trap.** Swapped A/B gives consistent garbage, or a stream of `00` bytes with framing errors, at the right settings. Swap A/B before touching parity or stop bits. Idle voltages are not a reliable polarity guide.

**Auto-direction transceivers do not work here** (U094 / CA-IS3082W, Atomic RS485 Base, MAX13487E). They only drive "0" bits and rely on bias resistors for "1" bits. The WiFi module loads the pair with about 200-300 ohm, so idle A-B collapses to about 0.06 V and the controller can't read our "1"s. A MAX3485 with its enable pin driven by the ESP32 worked on the first try.

### 1.2 Frame format

```
$<type>,Field1,Field2,...,!,AA,55<CR>
```

**Field numbering (all frame types).** `<type>` (`$G0`, `$A7`, `$S6` ...) is field 0. The fields after it are numbered from 1: Field1, Field2, ... up to the `!` of the trailer. Docs name a field (`<mode>`, `<pumps>`, `<count>`) and give its number once, in the layout table of that frame type. Numbers are used by the firmware where it takes one: the `*_status_field` substitutions, Learning Mode's "field N changed" log lines and the `g0_raw[]` array all use these numbers (Learning Mode's field 3 is `<pumps>`).

- ASCII text. Commas are real bytes (0x2C). `$` starts a frame, `\r` (0x0D) ends it. No `\n`, no preamble.
- `!,AA,55` is a fixed trailer on every frame. **No checksum** (no sum, XOR or CRC fits).
- Field 1 is `0` on status, reads and simple commands, and `1` on settings writes (`$S5`, `$S6`, `$S8`, `$T3`-`$T9`, `$A9`). Always send it exactly as shown.
- **Encodings differ per message, the biggest gotcha:**
  - `$G0`, `$A4`, `$A7`, `$S3`, `$G7`: hex (`5A` = 90).
  - `$G2` clock and `$S6`: decimal digits (`21` = 21).
  - Schedules (filter, silent, no-heat) in registers and in `$S5`/`$A9`/`$G9`: BCD-style, hex digits read as decimal (`0x23` = 23 h).

Raw bytes of a real frame, `$A0,0,07,!,AA,55\r`:
```
24 41 30 2C 30 2C 30 37 2C 21 2C 41 41 2C 35 35 0D
$  A  0  ,  0  ,  0  7  ,  !  ,  A  A  ,  5  5  CR
```

### 1.3 Names used on this tub

| Our name | Panel / app name | Notes |
|---|---|---|
| Jet 1 | Pump 1 / Jet 1 | Two speeds. Low = "recirculate" on the panel; high = jets. |
| Recirculation Active | recirc icon | Jet 1 on low. The spa runs it by itself (after priming, while heating, during filter cycles, and during the short Energy Interval run below). We never set it. |
| Jet 2 (pump 2) | "Option" in the app | Runs the second pump on this tub, through the Option output. The app's "Jet 2" control does nothing here. On a tub with a real second pump (reported by another owner, 2026-12-18) the key is `01` and the status is `<pumps>` bit 2. |
| Economy | Energy Saving, "E" icon | Heat mode 01. |

Terminology: the code and docs say "pump"; "Jet 1" and "Jet 2" are the names on the Home Assistant entities only. Tub configurations vary between models, so pump 2 is set by three substitutions (in the wrapper): `pump2_key` (`0x08` here, `0x01` on the reported tub), `pump2_status_field` (`5` = `<heat>` here, `3` = `<pumps>` on the reported tub) and `pump2_status_bitmask` (`0x01` here, `0x04` on the reported tub).

**Energy Interval** (older notes call it "mandatory recirculation"). On a timer the spa runs Jet 1 on low for about 60 s, with no ozone, no Jet 2 and no light, to get a fresh water temperature. The `$G0` `<filter>` field shows `08` during it (2.4); the firmware reports it as "Energy Interval Run".

- **The period is register 0x59, in minutes. Confirmed (2026-12-15):** set to 30, it ran at :05 and :35, 14 times in a row from 16:35 to 23:05. The spa shipped at `F0` = 240 (4 h). The CalSpas manual calls it *Energy Interval* and suggests 15 minutes for cold climates.
- **If the water needs heat,** the heater starts about 35 s into the run and the pump keeps going until the spa is satisfied. The run bit clears after about 7 minutes even if heating continues.
- **Silent Time and filter cycles.** No run shows during a filter cycle (seen 2026-12-06 to 12-11). Silent Time stops them too (seen: no run at 23:35 on 2026-12-15 with Silent Time from 23:05).

---

## 2. JP18 (WiFi bus)

### 2.1 Physical

- JP18 on the controller board, silkscreen "RS485 wifi". JST XH 4-pin, 2.54 mm.
- Pins: A, B, GND and a supply pin that measures **4.88 V** (not 12 V). The supply also powers the WiFi module; its current capacity is unknown. Our cable has the supply wire cut.
- Meant for the WiFi module (an ESP32-C3). With a Y-cable, the WiFi module and our ESP32 share the pair.
- **Safety:** breaker off for every plug or unplug on JP18. A short on this header killed a board on 2026-10-21.

### 2.2 Our hardware (working since 2026-12-02)

```
 ESP32 (AtomS3 Lite)      MAX3485 board               JP18
 -------------------      -------------               ----
 3V3  ------------------- VCC
 G    ------------------- GND ----------------------- GND
 G5   ------------------- EN   (high = transmit)
 G7 (TX) ---------------- pin labelled "RXD" (DI)
 G6 (RX) ---------------- pin labelled "TXD" (RO)
                          A ------------------------- A
                          B ------------------------- B
 5V (AtomS3 5V pin) ------------------------------- JP18 pin 4 (5 V)
```

- The board's TXD/RXD labels are from the ESP32's side, so they look crossed. ESPHome: `tx_pin: GPIO7`, `rx_pin: GPIO6`, `flow_control_pin: GPIO5`.
- The board has a fixed ~120 ohm terminator (left in).
- **No bias resistors (2026-12-03):** the 330 ohm pull-ups (A -> 3V3, B -> GND) were removed with the WiFi module unplugged, and everything still works. They were added when the WiFi module loaded the pair (idle A-B about +0.30 V with them). If a WiFi module or another device goes back on the pair, refit them.
- **Powered from JP18 (2026-12-03):** the ESP32 runs from JP18 pin 4 (5 V, 4.88 V measured), no USB. So it restarts whenever the spa does, which is why nothing may depend on catching the boot dump (section 5). Never connect USB and JP18 power at the same time.
- **WiFi module removed** (Y-cable gone); the ESP32 is the only device on JP18.

### 2.3 Boot

`$F2,0` is the controller asking "is a WiFi module there?". It only appears at boot (all logged probes, Nov 30 to Dec 3) and is never relayed to the cloud.

| | No WiFi module | WiFi module plugged in, not answering | WiFi module answering |
|---|---|---|---|
| Seen | Oct 2026; Dec 3, 7:55 AM (boot A) | Nov 12 (never set up in the app) | Nov 30; Dec 2, 8:29 PM |
| `$F2,0` probes | 5, 10 s apart, then stops | 5, 10 s apart | 1 |
| WiFi module answer | none | none | `$F2,0,6E` ~0.3 s after the probe, repeated 5-9 times 0.5-1 s apart |
| Startup (`$G2`, `$G1`, dump) | ~5 s after the first probe (Dec 3); ~45 s, after all 5 probes (Oct, Nov) | after all 5 probes | ~5 s after the probe |
| Register 0x7E | 00 | 00 | 01 |
| Commands accepted | **yes** (boot A, during priming) | not tested | yes |

Example, answered boot:
```
$G0,0,01,00,40,10,64,00,!,AA,55     controller: status, priming
$F2,0,!,AA,55                       controller: WiFi module there?
$F2,0,6E,!,AA,55                    WiFi module: yes (repeated 5-9 times)
$G2,0,26,12,02,09,00,00,05,!,AA,55  controller: clock, not set (day 09)
$G1,0,02,C0,51,!,AA,55              controller: identity
$A7,0,1E,32,...                     controller: register dump, 7 frames
```
The dump covers registers 0x00-0x1D, 0x32-0x4F, 0x46-0x5E, 0x5F-0x77, 0x78-0x95 and 0xA0-0xB3 over about 2 s.

- Priming (mode 01) lasts about 4 min, or until RETURN is pressed. Jet 1 low starts by itself about 1 s after it ends.
- **Commands are accepted during priming** from about 8 s after power-up, with or without a WiFi module.
- A power cycle resets the clock to 00:00, day 09. Settings and schedules survive it.

Boot A (2026-12-03, 7:55 AM, WiFi module unplugged) settled the main question: **the controller accepts our commands without a WiFi module.** Clock set, Light on/off (~170 ms) and setpoint 101/102 °F were all accepted during priming. We don't need to imitate the WiFi module's `$F2` answer. (Our own `$F2,0,6E` answers were ignored on Nov 30, but that was with the old U094 transceiver and was never retried.)

Boot C (2026-12-03, 1:24 PM, WiFi module paired and online, app open on the phone, ESP32 polling). Seen in the ESP32 log; times are from the log:

| Time | +s from `$F2` | Frame | Notes |
|---|---|---|---|
| 13:23:46.8 | -33.0 | `$G0,0,00,01,...` | last frame before the power cut |
| 13:23:56-13:24:16 | | ESP32 `$G0,0` polls | no reply while powered off |
| 13:24:17.960 | -1.8 | `$G0,0,01,00,40,10,64,00` | first frame after power-up: priming (mode 01), ozone on; a second `$G0` 0.9 s later |
| 13:24:19.751 | 0 | `$F2,0` | the only probe |
| 13:24:19.931 | +0.18 | `$F2,0,6E` | WiFi module's first answer; 4 more at 21.06, 21.99, 23.00, 24.03 (5 answers, ~1.0 s apart) |
| 13:24:24.756 | +5.0 | `$G2,0,26,12,03,09,00,01,06` | clock not set (day 09); time reads 00:01:06 |
| 13:24:24.976 | +5.2 | `$G1,0,02,C0,51` | identity |
| 13:24:24.983 | +5.2 | `$G0,0,01,...` | status |
| 13:24:25.361-27.116 | +5.6 to +7.4 | `$A7` dump, 7 frames | 0x32, 0x00, 0x32 (10 regs), 0x46, 0x5F, 0x78, 0xA0; 200-350 ms apart. Boot counter 0x43 = F4 (was EE: +6). 0x7E = 01 |
| 13:24:27.313 | +7.6 | `$G0,0,01,...` | status |
| 13:24:45.595 | +25.8 | ESP32 `$S6` | clock sync 20 s after the dump, as designed; `$G2` echo 10 ms later |
| 13:25:04.129 | +44.4 | `$A4,0,0A,00` | **first frame from the WiFi module/app after boot** (39 s after the dump) |
| 13:25:04-13:25:46 | | `$A4` sweep | 00, 0A, 14, 1E, then restarted at 00 and went on through 28, 32, 3C, 46, 50, 5A (14 reads, ~2 s apart, mixed with `$G5`/`$G7`/`$G3`). It stopped at 0x5A, not 0xB4 |
| from 13:25:35 | | `$G5`, `$G7`, `$G3`, `$G2`, `$G8` | repeating, each about every 30 s while the app stays open |

Also seen in boot C:
- With the app open, the controller sends `$G0` on its own every 1-5 s, but **not during priming**: from power-up until priming ended, every `$G0` was a reply to the ESP32's poll. The broadcasts resumed the moment priming ended.
- Priming (mode 01) ended at 13:28:01, 3 min 43 s after power-up; Jet 1 low started 0.8 s later and ozone went off at the same moment. Heating started at 13:28:36.
- Opening the app's General Info screen sent no new frames; the app kept its normal `$G5`/`$G7`/`$G3`/`$G2`/`$G8` cycle.
- All `$G3` and `$G5` replies were `00` (°F).

Still open:
- Paired WiFi module with its WiFi down.
- Why the startup timing differed between Nov and Dec with no WiFi module answering.
- Why the WiFi module's answer pattern varies: 9 answers ~0.53 s apart (4 boots), 5 ~1.02 s apart (2 boots), 7 on Dec 2.

### 2.4 Controller Broadcasts

#### `$G0` status

**When:** see "When status frames are sent" below. In short: the controller sends it by itself, irregularly and often (every 1-3 s while the circulation pump runs, almost never when idle), right after any command, and in reply to `$G0,0`. The ESP32 listens, and asks for it only after 5 s without one.

#### When status (`$G0`) frames are sent

Measured on 2026-12-13, 09:35-14:07 MT (4.5 h, DEBUG log, no WiFi module, spa heating then idle); 6,563 `$G0` frames:

| Source | Frames | Share |
|---|---|---|
| Reply to an ESP32 `$G0,0` poll (within 0.6 s of our TX) | 1,436 | 22% |
| After another command we sent (the spa's reply) | 84 | 1% |
| **Unprompted** (no TX of ours in the 0.6 s before) | 5,043 | 77% |

- **The spa sends status by itself, irregularly.** Inside bursts the spacing is about 1 s (median 1.04 s); overall 0-51 frames a minute. There is no fixed 5 s cadence from the controller. Seen, high confidence.
- **It depends on activity.** With the circulation pump on (heating, filter cycles): about 18-20 unprompted frames a minute (one per 3 s) over 256 minutes. Heater low stage: about 5 a minute. Idle (pump and heater off): about 0.6 a minute, but that sample is only 7 minutes. Association, not proven cause: the pump runs through all heating, so pump and heater can't be told apart here. Jets, panel activity and priming were not studied. Medium confidence for the pump link, low for the idle figure.
- **The 5 s rhythm in the logs is the ESP32's own poll.** The ESP32 checks every second; if the last `$G0` is 5 s old (or older) and it has not asked in the last 5 s, it sends `$G0,0`. The reply resets the timer. Averaged over the window that is about 300 polls an hour (one per 12 s); on a quiet idle spa it is one about every 6 s (e.g. 09:40:02.154 and 09:40:08.159, each answered about 0.2 s later). It never polls while Enable Hot Tub Control is off; in Learning Mode only the Learning Mode polls run. (The Status Polling switch was removed 2026-12-15: polling is always on.)
- **The "25-30 min waves" seen on Dec 3 and 4 were probably periods when the pump ran.** Not verified.

What the ESP32 sends (the full list, firmware `esphome-neo-core.yaml`):

| What | When |
|---|---|
| `$G0,0` | after 5 s without a status frame; and once every 60 s whatever else arrived; and after every command (see below) |
| `$G7,0` | every 60 s |
| `$G2,0` | every 5 min, and after a clock set |
| `$A4` reads, 0x3C-0x8B (8 reads) | 15 s after start-up and every 10 min |
| Read-back of a write | about 1 s after every write, see below |

**Always read after a write.** Every write frame the ESP32 sends (setpoint `$S3`, units `$S1`, heat mode `$S4`, filter cycle `$S5`/`$T9`, clock `$S6`, Serenity/timeouts `$T7`/`$T3`, register writes `$A9`, keys `$A0`) is followed by a read of what it changed: a `$A4` read of the register block (setpoint, units: also `$G7`; clock: `$G2`; keys: `$G0`). Register writes are compared with what was written: the log shows `Change confirmed: Setpoint = 100 F (register 0x5E)` at INFO, or `Change NOT confirmed: <setting> expected ..., spa has ...` at WARN (also if no read-back arrived within 15 s). `$T9` is read back but not compared (day-mask format not settled). Reads only count if they were sent after the write. This does not rely on the `$A7` announcement.

```
$G0,0,<mode>,<pumps>,<acc>,<heat>,<temp>,<filter>,!,AA,55
```
Example: `$G0,0,00,01,80,90,62,00,!,AA,55` = normal, Jet 1 low, light on, heating, 98 °F, no filter cycle.

Fields are numbered from the type token: `$G0` is `<type>` (field 0), the constant `0` is Field1, and the named fields follow. The firmware, Learning Mode and the `*_status_field` substitutions use these numbers.

| Field | Name | Format | Description |
|---|---|---|---|
| 0 | `<type>` | text | `$G0` |
| 1 | Field1 | constant | Always `0` |
| 2 | `<mode>` | bitmap | Priming and Serenity, below |
| 3 | `<pumps>` | bitmap | Jet 1 low/high, below |
| 4 | `<acc>` | bitmap | Light and ozone, below |
| 5 | `<heat>` | bitmap | Heater, at-temperature and Jet 2, below |
| 6 | `<temp>` | hex | Water temperature. °F directly; in °C mode °C × 2 (`4B` = 37.5 °C), see Set Temp |
| 7 | `<filter>` | bitmap | Which filter cycle is running, below |

The diagrams below follow the usual datasheet layout. Bit 7 is on the left. Mask is the value of that bit (or bit range) in the byte, e.g. bit 0 = 0x01, bit 2 = 0x04, bit 7 = 0x80. Access R means the controller sets the bit and we only read it. Reset is the value in the first `$G0` after power-up (`$G0,0,01,00,40,10,64,00`).

##### `<mode>`

![G0 mode bit diagram](img/g0-mode.svg)

| Mask | Bit | Name | Access | Reset | Description |
|---|---|---|---|---|---|
| 0x80 | 7 | Unknown | R | 0 | Never seen set. |
| 0x40 | 6 | SRN | R | 0 | Serenity mode. Always set together with bit 4. |
| 0x20 | 5 | Unknown | R | 0 | Never seen set. |
| 0x10 | 4 | SRN | R | 0 | Serenity mode. Always set together with bit 6. Why it takes two bits is unknown. |
| 0x0C | 3-2 | Unknown | R | 0 | Never seen set. |
| 0x02 | 1 | OVHT | R | 0 | **Heater Overheat (probable).** Seen set once, as mode `03` (with PRIME) on 2026-12-12 from the 14:13 power-up until the next power cycle: the panel showed "Heater Overheat, press RETURN to exit" (RETURN did nothing), the circulation pump never started, the heater ran at full power for 8 s and tripped off, and keys from HA changed nothing. Cleared by a power cycle (2026-12-13 09:34; the next priming ended normally). Probable, not confirmed: it is the only `$G0` bit that differed in that state. The firmware's "Heater Overheat (Probable)" binary sensor is `v & 0x02`. |
| 0x01 | 0 | PRIME | R | 1 | Priming. Set for about 4 min after power-up, or until RETURN is pressed on the panel. |

Values seen: `00` = normal, `01` = priming, `50` = Serenity, `03` = priming plus bit 1, Heater Overheat (probable) (seen 2026-12-12 16:30:32 and 16:30:38, in a spa that was not heating, ignoring keys, and showing "Heater Overheat" on the panel). The firmware tests the bits (`v & 0x01` for priming, `(v & 0x50) == 0x50` for Serenity, `v & 0x02` for Heater Overheat), not the whole byte, so extra bits do not hide them. See [incident-2026-12-12-register-alert.md](incident-2026-12-12-register-alert.md).

##### `<pumps>`

![G0 pumps bit diagram](img/g0-pumps.svg)

| Mask | Bit | Name | Access | Reset | Description |
|---|---|---|---|---|---|
| 0xF8 | 7-3 | Unknown | R | 0 | Never seen set. |
| 0x04 | 2 | P2 | R | 0 | Pump 2 running, on tubs with a real second pump (reported by another owner, 2026-12-18; not seen on this tub). Pump 2 on this tub shows in `<heat>` bit 0. Set `pump2_status_field: "3"` and `pump2_status_bitmask: "0x04"` to use it. |
| 0x02 | 1 | J1H | R | 0 | Jet 1 running at high speed (jets). |
| 0x01 | 0 | J1L | R | 0 | Jet 1 running at low speed (Recirculation Active). The spa starts it by itself. |

Values seen: `00` = Jet 1 off, `01` = Jet 1 low, `02` = Jet 1 high.

##### `<acc>`

![G0 acc bit diagram](img/g0-acc.svg)

| Mask | Bit | Name | Access | Reset | Description |
|---|---|---|---|---|---|
| 0x80 | 7 | LIGHT | R | 0 | Light on. |
| 0x40 | 6 | OZONE | R | 1 | Ozone generator running. The spa runs it on its own schedule; read only (reported as the Ozone sensor). |
| 0x3F | 5-0 | Unknown | R | 0 | Never seen set. |

##### `<heat>`

![G0 heat bit diagram](img/g0-heat.svg)

| Mask | Bit | Name | Access | Reset | Description |
|---|---|---|---|---|---|
| 0x80 | 7 | HEAT | R | 0 | **Heater on, start-up stage (110 V).** Panel: heater icon with one bar. Every heating run in the logs (Nov 30 to Dec 4) begins with this bit; see `<filter>` bit 7. Confirmed 2026-12-04: one bar on the panel at 13:58:34, 110 V measured across the heater. |
| 0x40 | 6 | AT_TEMP | R | 0 | Water at or above the setpoint. |
| 0x20 | 5 | Unknown | R | 0 | Never seen set. |
| 0x10 | 4 | Unknown | R | 1 | Always set so far. |
| 0x0E | 3-1 | Unknown | R | 0 | Never seen set. |
| 0x01 | 0 | P2 | R | 0 | Option output on, which runs pump 2 (shown as Jet 2 in HA) on this tub. |

Common values: `10` = idle, `90` = heater on (start-up, 110 V), `50` = at temperature, `11` = Jet 2 on.

##### `<filter>`

![G0 filter bit diagram](img/g0-filter.svg)

Field7 of `$G0`. Bits 0-5 say what is running; bits 6 and 7 belong to the heater.

| Mask | Bit | Name | Status | Description |
|---|---|---|---|---|
| 0x80 | 7 | HEAT2 | Confirmed | Heater on at full power (220 V, three bars on the panel). |
| 0x40 | 6 | Unknown | Seen | On for up to about 40 s while the heater steps up from start-up to full power. Meaning unknown. |
| 0x20 | 5 | FC4 | Confirmed | Filter cycle 4 running. |
| 0x10 | 4 | FC3 | Confirmed | Filter cycle 3 running. |
| 0x08 | 3 | EI | Seen | **Energy Interval** run: the spa's short temperature check with Jet 1 low (1.3). |
| 0x04 | 2 | Unknown | Unknown | Never seen set. |
| 0x02 | 1 | FC2 | Confirmed | Filter cycle 2 running. |
| 0x01 | 0 | FC1 | Confirmed | Filter cycle 1 running. |

Examples: `00` = nothing running, `08` = Energy Interval run, `01` = filter cycle 1, `A0` = filter cycle 4 with the heater at full power.

**Heater.** The heater has two stages, never on together: start-up (110 V) is `<heat>` bit 7 (field 5), and full power is `<filter>` bit 7 (field 7). After about 4.5 min of heating the first clears and the second comes on. Both clear when heating stops.

**Firmware.** Bit 3 is the "Energy Interval Run" sensor. Bits 0, 1, 4 and 5 give "Active Filter Cycle" (if more than one were set, the lowest cycle number is shown). Bit 7 counts as heating. Bits 0-6 are logged at INFO as `RX: Filter field bits <old> -> <new>` when they change. Learning Mode ignores this whole field (`learn_ignore_masks`).

**Unknown bits:** every bit marked "Never seen set" in the `$G0` tables above is a documented unknown. If one is set, the firmware turns on the "Unknown Status Bits" binary sensor for at least 60 s and logs `RX: Unknown status bits: $G0 field <n> = <byte>, undocumented bits <mask> set (new: <mask>)` at WARN the first time per field and ESP32 run. Known-bit masks: mode `53` (bit 1 is Heater Overheat and has its own sensor), pumps `03`, acc `C0`, heat `D1`, filter `FB`. When a new bit shows up, document it here and add it to the mask.

#### `$G2` clock

**When:** not on a timer. Once at boot, right after every Set Date/Time, and in reply to `$G2,0`. It looked like a once-a-minute broadcast only because the WiFi module polls it while the app is open. With no WiFi module, none arrived for over an hour (Dec 3). The ESP32 polls it every 5 minutes.

```
$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>,!,AA,55     (decimal)
```
Example: `$G2,0,26,12,02,02,21,15,00,!,AA,55` = 2026-12-02 21:15:00, Wednesday.

| Field | Name | Format | Description |
|---|---|---|---|
| 0 | `<type>` | text | `$G2` |
| 1 | Field1 | constant | Always `0` |
| 2 | `<yy>` | decimal | Year, 2 digits (`26` = 2026). |
| 3 | `<mm>` | decimal | Month, 01-12. |
| 4 | `<dd>` | decimal | Day, 01-31. |
| 5 | `<dow>` | decimal | Day of week: Monday = 00 ... Sunday = 06. **`09` = clock not set since power-up** (once thought to be a constant; it isn't). |
| 6 | `<hh>` | decimal | Hour, 00-23. |
| 7 | `<mm>` | decimal | Minute. |
| 8 | `<ss>` | decimal | Second. |

#### `$G1` identity

**When:** once at boot, right after the first `$G2`.

`$G1,0,02,C0,51,!,AA,55` (current board; the old board sent `06,C0,80`). Fields unknown.

#### `$A7` register announcements and boot dump

**When:** two cases.
1. **Boot dump:** once at boot, seven frames covering registers 0x00-0xB3 (with gaps, see 2.3).
2. **Announcement:** whenever a setting changes, whoever changed it (our command, the app, or the panel). The controller announces the new value of each changed register so the panel and WiFi module can update their copies. A **single-register announcement** is one register (count `01`), e.g. after a setpoint or heat-mode change. Schedule changes are announced as 4- or 5-register frames. `$A7,0,01,95,00` also repeats during pairing and while someone is using the panel menus (meaning unknown).

```
$A7,0,<count>,<start reg>,<data>,!,AA,55     (hex)
```
Fields: 0 `<type>` (`$A7`), 1 Field1 (always `0`), 2 `<count>`, 3 `<start reg>`, 4 `<data>` (`<count>` register bytes, the first one is register `<start reg>`).

| Example | Means |
|---|---|
| `$A7,0,01,5E,66` | single register: setpoint (0x5E) is now 102 °F |
| `$A7,0,01,5D,01` | single register: heat mode is now Economy |
| `$A7,0,05,87,7F23150830` | 5 registers from 0x87: no-heat schedule |
| `$A7,0,19,5F,7F080102007F2002...` | boot dump: 25 registers from 0x5F (filter cycles) |

**`$A7` is the controller talking. Sending it is not a write:** our `$A7,0,01,5D,01` got the reply `$A7,0,01,5D,00` (the current value) and nothing changed. Use the Write Commands in section 2.6.

#### `$H6` acknowledge

**When:** about 120-200 ms after the controller announces a **new setpoint**. So far only after setpoint changes; not seen after heat mode, filter or units changes.

`$H6,0,00,!,AA,55`

- **Sender: the panel.** It still arrives with the WiFi module unplugged (boot A). Our guess is that the panel confirms it has updated its display.
- With the WiFi module plugged in, the WiFi module may also send one; we can't tell the two apart on the wire.

#### `$H3` (new, unknown)

**When:** seen twice unprompted on Dec 3, at 1:15 AM and 6:30 AM, each just before a `$G0` wave. Both are filter-cycle starts: 6:30 AM is cycle 1, and 1:15 AM is cycle 3 (moved there on the panel; the change was never announced on JP18, only seen in the boot dump and `$G9`).

`$H3,0,01,32,!,AA,55`. Meaning unknown. Possibly a filter-cycle or schedule event.

#### `$F2`, `$F1`

`$F2,0`: the boot probe (section 2.3). `$F1,0`: seen twice during pairing attempts on Nov 30, meaning unknown.

### 2.5 Read Commands

**The controller answers these on JP18, believing them to be coming from the WiFi app.** Replies come within about 40-220 ms. In the replies below, `<nn>` is one hex byte and `<..>` fields are described in the Returns column.

| Setting | Send | Expected reply | Returns |
|---|---|---|---|
| Live status | `$G0,0` | `$G0,0,<mode>,<pumps>,<acc>,<heat>,<temp>,<filter>` | Same layout and bit maps as the `$G0` broadcast (2.4). Confirmed (ESP32) 2026-12-03: `$G0,0,00,00,00,10,66,00` in ~200 ms. |
| Date/Time | `$G2,0` | `$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>` | Decimal. dow: Mon = 00 ... Sun = 06, **09 = clock not set** since power-up. |
| Unknown | `$G3,0` | `$G3,0,<nn>` | Always `00` so far. |
| Units | `$G5,0` | `$G5,0,<nn>` | `00` = °F, `01` = °C. Confirmed (app, 2026-12-03): `01` while in °C. |
| Set Temp | `$G7,0` | `$G7,0,<nn>` | Setpoint in current units: °F whole degrees (`66` = 102 °F); °C × 2 (`4E` = 39.0 °C). |
| Heat Mode | `$G8,0` | `$G8,0,<nn>` | `00` = Normal, `01` = Economy, `02` = Vacation. Confirmed (ESP32) 2026-12-03: all three modes read back correctly. |
| Filter Cycles 1-2 | `$G9,0,1` | `$G9,0,F1,<hh>,<mm>,<dh>,<dm>,<days>,F2,<hh>,<mm>,<dh>,<dm>,<days>` | Per cycle: start hh mm, duration hh mm (BCD), day mask (2.7). |
| Filter Cycles 3-4 | `$G9,0,2` | `$G9,0,F3,...,F4,...` | Same layout. |
| Registers | `$A4,0,0A,<start>` | `$A4,0,<r0><r1>...<r9>` | 10 registers from `<start>`, 2 hex digits each; meanings in the register map (2.7). |

Examples:
```
$G8,0,!,AA,55     -> $G8,0,01                                    Economy
$G7,0,!,AA,55     -> $G7,0,66                                    setpoint 102 °F
$G2,0,!,AA,55     -> $G2,0,26,12,02,02,21,15,00                  Wed 2 Dec 2026 21:15:00
$G9,0,1,!,AA,55   -> $G9,0,F1,08,00,02,00,7F,F2,20,00,02,00,7F   FC1 08:00 for 2:00, FC2 20:00 for 2:00, every day
$A4,0,0A,5A,!,AA,55 -> $A4,0,01000000657F08000200                registers 0x5A-0x63: 0x5D heat mode 00,
                                                                 0x5E setpoint 0x65 = 101 °F, 0x5F-0x63 filter cycle 1
```

Settings with no `$G` read (12/24 hr mode, no-heat time, silent time, timeouts, WiFi module flag) are read with `$A4`. Eight `$A4` reads cover every known register: `3C`, `46`, `50`, `5A`, `64`, `6E`, `78`, `82`. The WiFi module's full sweep is 19 reads (00 to B4, about 45 s).

### 2.6 Write Commands

**The controller accepts these on JP18, believing them to be coming from the WiFi app.** They work during priming and with no WiFi module present. Every write is answered within about 60-300 ms, usually by an `$A7` announcement of the register(s) that changed (2.4), which doubles as the confirmation. If no reply comes, the command was not taken; resend once.

#### Spa Controls: `$A0,0,<control>`

**Fields:** field 0 is `<type>` = `$A0`; Field1 = `0`; Field2 = `<control>` (key code, hex).

**Expected reply:** a `$G0` status frame (2.4) with the changed bit, 117-222 ms later. No `$A7`, since controls aren't settings.

| Control | Does on this tub | Change in the `$G0` reply | Confidence |
|---|---|---|---|
| `00` | Jet 1: steps off -> low -> high -> off | `<pumps>`: 00 -> 01 -> 02 -> 00 | Confirmed (ESP32), 123-176 ms |
| `01` | Sent by the app's "Jet 2" button; nothing happened on this tub. On a tub with a real second pump it toggles pump 2 (set `pump2_key: "0x01"`) | none here; `<pumps>` bit 2 there | Seen (app capture, 2026-12); other tub reported by another owner, 2026-12-18, not tested by us |
| `07` | Light toggle | `<acc>` bit 0x80 | Confirmed (ESP32), 117-222 ms |
| `08` | Option: Jet 2 toggle | `<heat>` bit 0x01 | Confirmed (app) |
| `02`-`06` | seen on the panel bus, unidentified | | Unknown |

Examples:
- Light on (from off): `$A0,0,07,!,AA,55` -> `$G0,0,00,00,80,10,66,00` (light bit set).
- Jet 1 off to high: `$A0,0,00` twice, about 0.7 s apart -> `$G0` with `<pumps>` = `01`, then `02`.

All controls are toggles. The firmware reads the current state first and only sends when a change is needed.

#### Set Temp: `$S3,0,<nn>`

**Fields:** field 0 is `<type>` = `$S3`; Field1 = `0`; Field2 = `<nn>` (setpoint, hex).

One byte, hex, in the current units.

**Expected reply:** `$A7,0,01,5E,<nn>` (register 0x5E = setpoint, echoing the new value), then `$H6,0,00` from the panel about 120-200 ms later.

**Why °C is × 2:** the setpoint register holds one whole number (0-255). In °C the panel works in half degrees (38.5, 39.0, 39.5), which a whole number can't hold, so the spa stores °C × 2: 39.0 °C is stored as 78 (`4E`), 38.5 °C as 77 (`4D`). In °F it stores whole degrees directly. The water temperature in `$G0` uses the same rule.

| Want | Send | Reply |
|---|---|---|
| 102 °F | `$S3,0,66,!,AA,55` | `$A7,0,01,5E,66`, then `$H6,0,00` |
| 95 °F | `$S3,0,5F,!,AA,55` | `$A7,0,01,5E,5F` (Confirmed (ESP32), 184 ms) |
| 39.0 °C (°C mode) | `$S3,0,4E,!,AA,55` | `$A7,0,01,5E,4E` (Inferred) |

Read back with `$G7,0` -> `$G7,0,<nn>`. The panel limits Up/Down to 104 °F; whether the controller accepts more over the bus is untested. The firmware allows 60-104 °F (about 16-40 °C).

#### Set Date/Time: `$S6,1,D,<yy>,<mm>,<dd>,W,<dow>,T,<hh>,<mm>,<ss>`

**Fields:** field 0 is `<type>` = `$S6`; Field1 = `1`; Field2 = `D` (literal); Field3 = `<yy>`; Field4 = `<mm>`; Field5 = `<dd>`; Field6 = `W` (literal); Field7 = `<dow>`; Field8 = `T` (literal); Field9 = `<hh>`; Field10 = `<mm>`; Field11 = `<ss>`.

Decimal. dow Monday = 0. Sets date and time together.

**Expected reply:** `$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>` with the new date and time, 170-300 ms later. No `$A7` (the clock isn't a register).

Example, Wed 2 Dec 2026 9:15:00 PM:
```
$S6,1,D,26,12,02,W,2,T,21,15,00,!,AA,55
-> $G2,0,26,12,02,02,21,15,00
```
Second example, Fri 1 Jan 2027 7:05:00 AM: `$S6,1,D,27,01,01,W,4,T,07,05,00,!,AA,55` -> `$G2,0,27,01,01,04,07,05,00`.

Confirmed (ESP32), including during priming. With the **Sync Spa Clock** switch on, the firmware sends it (from HA's time) when the ESP32 starts, when the spa's clock reads "not set" (dow 09), and at an hourly check if the clock is `clock_drift_s` (60 s) or more out. With the switch off, or in Learning Mode, it never writes the clock.

#### Set Heat Mode: `$S4,0,<nn>`

**Fields:** field 0 is `<type>` = `$S4`; Field1 = `0`; Field2 = `<nn>`.

`<nn>`: `00` = Normal, `01` = Economy, `02` = Vacation.

**Expected reply:** `$A7,0,01,5D,<nn>` (register 0x5D = heat mode, echoing the new mode).

| Mode | Send | Reply |
|---|---|---|
| Normal | `$S4,0,00,!,AA,55` | `$A7,0,01,5D,00` |
| Economy | `$S4,0,01,!,AA,55` | `$A7,0,01,5D,01` (Confirmed (ESP32)) |
| Vacation | `$S4,0,02,!,AA,55` | `$A7,0,01,5D,02` (Confirmed (app)) |

Read back with `$G8,0` -> `$G8,0,<nn>`.

#### Set Units: `$S1,0,<nn>`

**Fields:** field 0 is `<type>` = `$S1`; Field1 = `0`; Field2 = `<nn>`.

`<nn>`: `00` = °F, `01` = °C.

**Expected reply:** `$A7,0,01,73,<nn>` (register 0x73 = units). The controller converts the setpoint but does not announce it, so read it with `$G7,0` (the ESP32 does this automatically). Readback `$G5,0` -> `$G5,0,<nn>`.

Example (app, 2026-12-03, confirmed): `$S1,0,01,!,AA,55` -> `$A7,0,01,73,01` in 0.26 s; `$G7` then read `4E` (39.0 °C, from 102 °F), water `4C` (38.0 °C), `$G5` read `01`. `$S1,0,00` -> `$A7,0,01,73,00`, `$G7` read `66` (102 °F) again. Unlike a raw `$A9` write to 0x73, `$S1` converts the setpoint.

#### Set 12/24hr Clock Mode: `$S8,1,<nn>`

**Fields:** field 0 is `<type>` = `$S8`; Field1 = `1`; Field2 = `<nn>`.

`<nn>`: `00` = 12 h, `01` = 24 h.

**Expected reply:** `$A7,0,01,5C,<nn>` (register 0x5C = clock mode).

Example: `$S8,1,01,!,AA,55` -> `$A7,0,01,5C,01` (24 h). Confirmed (app).

#### Set Filter Cycle: `$S5,1,F<n>,T,<hh>,<mm>,D,<dh>,<dm>`

**Fields:** field 0 is `<type>` = `$S5`; Field1 = `1`; Field2 = `F<n>` (the letter F and the cycle number); Field3 = `T` (literal); Field4 = `<hh>`; Field5 = `<mm>`; Field6 = `D` (literal); Field7 = `<dh>`; Field8 = `<dm>`.

`<n>` = cycle 1-4. Start time, then duration, BCD-style.

**Expected reply:** `$A7,0,04,<reg>,<hh><mm><dh><dm>`: four registers starting at the cycle's start-hour register (cycle 1 = 0x60, 2 = 0x65, 3 = 0x6A, 4 = 0x6F). The day mask isn't touched; see Set Filter Days.

Example, filter cycle 2 at 6:45 PM for 1 h 30:
```
$S5,1,F2,T,18,45,D,01,30,!,AA,55
-> $A7,0,04,65,18450130
```
Second example, filter cycle 3 at 2:15 AM for 45 min: `$S5,1,F3,T,02,15,D,00,45,!,AA,55` -> `$A7,0,04,6A,02150045`.

Confirmed (app); times confirmed (ESP32) on 2026-12-02. One attempt got no reply; resend if no `$A7` comes back.

#### Set Filter Days: `$T9,1,<n-1>,<days>`

**Fields:** field 0 is `<type>` = `$T9`; Field1 = `1`; Field2 = `<n-1>`; Field3 = `<days>`.

The app sends it right after Set Filter Cycle. `<n-1>` = cycle 0-3, `<days>` = day mask (2.7).

**Expected reply:** `$A7,0,01,<mask reg>,<days>` (cycle 1 = 0x5F, 2 = 0x64, 3 = 0x69, 4 = 0x6E).

Example, filter cycle 2 every day: `$T9,1,01,7F,!,AA,55` -> `$A7,0,01,64,7F`.

Confirmed (app, 2026-12-03): `$T9,1,00,01` -> `$A7,0,01,5F,01` (Sunday), `$T9,1,00,02` -> `$A7,0,01,5F,02` (Monday), `$T9,1,00,40` -> `$A7,0,01,5F,40` (Saturday), `$T9,1,00,2A` -> `$A7,0,01,5F,2A` (Mon/Wed/Fri), each 0.1-0.2 s after the `$T9`.

**The controller handles one write at a time.** The app sends `$S5` then `$T9` about 1.2-1.6 s later. When the `$S5` changed the time, the controller's `$A7` for it once took 1.5 s, and the `$T9` that arrived meanwhile was ignored (no `$A7`, `$G9` still showed `7F`). Wait for each write's `$A7` before sending the next. A `$S5` that changes nothing gets no `$A7`; `$S5,1,F1,T,00,00,D,00,00` (sent by the app after a restart) was ignored. Seen (app).

**Caution:** our `$T9` stored wrong masks on 2026-12-02 (the `$A7` echoed B2 and CB). We sent each `$T9` only 0.1-0.2 s after the `$S5`'s `$A7`, so it may be the same timing problem; untested with a longer gap. Until then, use Misc Settings instead: `$A9,1,01,<mask reg>,<days>`. Example, filter cycle 1 every day: `$A9,1,01,5F,7F,!,AA,55` -> `$A7,0,01,5F,7F`. Confirmed (ESP32).

#### Misc Settings: `$A9,1,<count>,<start reg>,<data>`

**Fields:** field 0 is `<type>` = `$A9`; Field1 = `1`; Field2 = `<count>`; Field3 = `<start reg>`; Field4 = `<data>` (`<count>` register bytes).

The general settings write. Hex for plain values, BCD for schedule bytes.

**Expected reply:** `$A7,0,<count>,<start reg>,<data>`, the same registers and values echoed back. An echo with different data means the controller rejected or altered the value.

| Example | Does | Expected reply | Confidence |
|---|---|---|---|
| `$A9,1,05,87,7F23150830` | No-heat time: every day, 23:15 for 8 h 30 | `$A7,0,05,87,7F23150830` | Confirmed (ESP32) |
| `$A9,1,05,54,7F23000900` | Silent time: every day, 23:00 for 9 h | `$A7,0,05,54,7F23000900` | Confirmed (app) |
| `$A9,1,01,64,7F` | Filter cycle 2 days = every day | `$A7,0,01,64,7F` | Confirmed (ESP32) |
| `$A9,1,01,59,1E` | Energy Interval (register 0x59) = 30 minutes | `$A7,0,01,59,1E` | Confirmed (ESP32) |
| `$A9,1,01,86,03` | Panel lock = Menu (`00` off, `01` panel, `02` temp, `03` menu; see 2.7) | `$A7,0,01,86,03` | Confirmed (ESP32, 2026-12-04) |
| `$A9,1,01,75,01` | Language = Spanish (`00`-`05`, see register 0x75); the panel switched at once | `$A7,0,01,75,01` | Confirmed (ESP32, 2026-12-04) |
| `$A9,1,01,73,01` | Units register = °C. **Doesn't convert the setpoint; don't use.** | `$A7,0,01,73,01` | Confirmed (ESP32) |
| `$A9,1,05,78,0000000013` | WiFi App Option Timer off (see below) | `$A7,0,05,78,0000000013` | Confirmed (ESP32) |

Schedule layout (5 bytes): `<days> <start hh> <start mm> <dur hh> <dur mm>`. `7F 23 15 08 30` = every day, 23:15, for 8 h 30.

**Units warning (2026-12-02):** `$A9,1,01,73,01` changed the units but **not** the stored setpoint. It stayed 100, which the spa then read as 50 °C (122 °F), and the heater came on. Changing units **on the panel** does convert (102 °F became 39 °C). Use Set Units (`$S1`) instead, then check the setpoint.

#### Set Timeouts: `$T3`, `$T6`, `$T7`

**Fields:** field 0 is `<type>` = `$T3`: Field1 = `1`; Field2 = `<high>`; Field3 = `<low>`; Field4 = `<0x48>`; Field5 = `<light>`. `$T6`: Field1 = `1`; Field2 = `<a>`; Field3 = `<b>`. `$T7`: Field1 = `1`; Field2 = `<a>`; Field3 = `<b>`.

**Expected reply:** an `$A7` announcement of the registers each one sets, as below.

**`$T3` confirmed (ESP32, 2026-12-03):** `$T3,1,0F,23,1E,2A,!,AA,55` -> `$A7,0,04,46,0F231E2A` in 0.3 s; the panel then showed pump high 15, pump low 35, light 42 min. Fields: `<high>`, `<low>`, `<0x48>`, `<light>`, minutes in hex. **Timeouts changed on the panel were not saved** (the menu reverted; nothing reached the registers), so set them with `$T3`. `$T6`, `$T7` not sent by us yet.

| App sent | Expected reply | Registers |
|---|---|---|
| `$T3,1,<ph>,<pl>,<x>,<lt>` e.g. `$T3,1,14,1E,28,25` | `$A7,0,04,46,<ph><pl><x><lt>` e.g. `$A7,0,04,46,141E2825` | 0x46-0x49 |
| `$T6,1,<a>,<b>` e.g. `$T6,1,05,02` | `$A7,0,02,51,<nn><a>` e.g. `$A7,0,02,51,3C05` | 0x51-0x52 |
| `$T7,1,<a>,<b>` e.g. `$T7,1,0A,02` | `$A7,0,01,53,<a>` e.g. `$A7,0,01,53,0A` | 0x53 |

The old notes map 0x46 = pump-high timeout, 0x47 = pump-low timeout, 0x49 = light timeout (minutes, hex); 0x48 unknown. So `$T3,1,14,1E,28,25` = pump high 20 min, pump low 30 min, 0x48 = 40, light 37. `$T6` changes unidentified registers (0x51-0x52); its second field (`02`) isn't stored. `$T7` is Serenity, below.

#### WiFi App Option Timer (use unknown): `$A9,1,05,78,<days><hh><mm><dh><dm>`

**Fields:** field 0 is `<type>` = `$A9` as in Misc Settings: Field1 = `1`; Field2 = `05`; Field3 = `78`; Field4 = the five bytes `<days><hh><mm><dh><dm>`.

The app's "Option timer" screen writes registers 0x78-0x7C with the usual schedule layout (day mask, start, duration, BCD). **We don't use it.**

**Expected reply:** `$A7,0,05,78,<data>` (the app's write was echoed after 2.9 s; ours after 0.3 s).

- App, 2026-12-03: `$A9,1,05,78,7F08570001` (8:57 AM for 1 min, every day) -> `$A7,0,05,78,7F08570001`. Confirmed (app). A second app save got no echo and wasn't stored.
- ESP32: `$A9,1,05,78,7F14160001` (2:16 PM for 1 min) -> echoed and stored, but **nothing changed in `$G0` at 2:16** (pumps, Option bit, heater). What it drives is unknown.
- Restored to the original `$A9,1,05,78,0000000013` (days `00` = off). Confirmed (ESP32).

#### Start Serenity: `$T7,1,<minutes>,02`

**Fields:** field 0 is `<type>` = `$T7`; Field1 = `1`; Field2 = `<minutes>` (hex); Field3 = `02` (always).

Starts Serenity mode for `<minutes>` (hex, 5-240; the app offers no "off"), or changes the length while it runs. Serenity turns off recirculation (Jet 1 low), the heater and Jet 2 (Option); the light is not affected.

**Expected reply:** `$A7,0,01,53,<minutes>` (register 0x53 = Serenity minutes), then `$G0` with `<mode>` = `50` within about 0.4 s. The firmware's Serenity switch starts it for `serenity_minutes` (30) and turns it off with `$T7,1,01,02`.

Example, 20 minutes: `$T7,1,14,02,!,AA,55` -> `$A7,0,01,53,14`, then `$G0,0,50,00,...` with the heat byte 90 -> 10. Confirmed (app, 2026-12-03).

- It ends by itself: the 20-minute run started 14:25:44 ended 14:45:04 (19 min 20 s). Mode `00`, recirculation back 1 s later, heater on 36 s after that; the water reading dipped to 94 °F for ~30 s while stagnant water flushed through. Seen (2026-12-03).
- **Ending it from the bus (ESP32, 2026-12-04):** `$T7,1,01,02` (1 minute) ended a running Serenity within 5 s (`$G0` mode back to `00`). `$T7,1,00,02` was accepted (`$A7,0,01,53,00`) but did **not** end it, and a Light key press (`$A0,0,07`) only toggled the light. Confirmed.
- A panel button press ends it (mode back to `00`, recirculation back on within 1 s). Serenity started on the panel sends no command on JP18; only `$G0` shows it.
- The app shows stale values after a change; the controller took every one (announced 45, 20, 10, 80 min).

#### WiFi App Reset (effect unknown): `$I0,0`

**Fields:** field 0 is `<type>` = `$I0`; Field1 = `0`; nothing else.

The app's "Reset" button sends `$I0,0,!,AA,55` (no data), repeated up to 3 times about 1-2 s apart.

**Expected reply:** none seen. No `$A7`, and `$G0` didn't change (2026-12-03, during Serenity). In the app, most status icons (pump, O3, F1, F2, broom) lit for about 10 s and then went out, so it may be an app-side display test or an alert reset. Seen (app). Not used by the ESP32.

### 2.7 Registers

The controller keeps its settings in a table of one-byte registers, addressed 0x00-0xFF. The panel, the WiFi module and the ESP32 each keep a copy, and the controller keeps them up to date. Settings live here; live state (pumps, light, heater, water temperature) does not, it is only in `$G0`.

#### Summary

- **Size:** 256 addressable bytes, one byte per register. All 256 can be read. The read command's start address is one byte, so nothing past 0xFF can be asked for, but a read starting at 0xFA returns 10 bytes (0xFA-0x103) and the repeating pattern of 0xC8-0xFF carries on into them. The table may be larger than what the bus can reach.
- **Known:** about 60 registers have a known meaning. Many others read `FF` or `00` and are probably unused.
- **Not code:** the controller's program lives in its microcontroller's own flash, which the bus can't reach. This table is only the settings and status bytes the controller shares with the panel and the WiFi module, like a config file it hands out.
- **Non-volatile, mostly:** setpoint, schedules, heat mode, units, locks and timeouts survive a power cycle, so they are saved (EEPROM or flash). Some bytes change by themselves and are live values or counters: the counter at 0x43, the date at 0x96-0x98, and probably 0x06/0x07 and 0x1A-0x1D. From outside we can't tell which bytes are saved and which are only in RAM. The clock is not in the table and resets at every power cycle.
- **Where things are:**

| Range | What's there |
|---|---|
| 0x00-0x42 | unknown status/config bytes; 0x06/0x07 and 0x1A-0x1D changed during the 2026-12-04 lockup (2.9) |
| 0x43 | a counter, meaning unknown: rises in steps of 6 at power-ups and also with panel menu use. **Not a boot counter** |
| 0x46-0x53 | timeouts and Serenity minutes |
| 0x54-0x58 | silent time |
| 0x59-0x5E | energy interval, clock format, heat mode, setpoint |
| 0x5F-0x72 | filter cycles 1-4 |
| 0x73-0x75 | units, rotate view, language |
| 0x78-0x7E | WiFi app option timer, WiFi module flag |
| 0x86 | panel lock |
| 0x87-0x8B | no-heat time |
| 0x95-0x98 | "menu opened" marker, a date |
| (none) | Special Temp (panel menu: heat once to 105 or 106 °F, then return to the normal setpoint). No bus traffic when set, and full reads of 0x00-0xFF with it on (105, and 106 in both heater stages) showed no change; the setpoint 0x5E stays at the normal value. Confirmed 2026-12-04. Not settable from the ESP32. |
| 0xA0-0xB3 | unknown, maybe equipment config |
| 0xC8-0xFF | a repeating 6-byte record, unknown |

- **How it was found:**
  1. Captures of the WiFi module: the app polled `$A4,0,0A,<start>` and got 10 bytes back, and the controller announced every change as `$A7,0,<count>,<start>,<bytes>`. Changing one setting in the app or on the panel showed exactly which byte moved (setpoint 0x5E, heat mode 0x5D, schedules, and on 2026-12-04 the lock at 0x86).
  2. The boot dump: at every power-up the controller sends 0x00-0xB3 in seven `$A7` frames.
  3. ESP32 reads: any 10 bytes on demand, so two full snapshots can be compared (as for the 2026-12-04 lockup).

#### How registers are read

| Way | Frame | Covers | Notes |
|---|---|---|---|
| Read request | `$A4,0,0A,<start>` -> `$A4,0,<10 bytes>` | any 10 registers from `<start>` | The reply carries no address, so match it to the request you just sent (the firmware remembers the last `<start>`). Reads 0x00-0xFF all work, 26 reads cover the whole table. Harmless: reading changes nothing. |
| Boot dump | `$A7,0,<count>,<start>,<data>` x 7 | 0x00-0x1D, 0x32-0x4F, 0x46-0x5E, 0x5F-0x77, 0x78-0x95, 0xA0-0xB3 | Sent once at every controller boot (2.3), and again when the panel asks for it at its own power-up. 0xB4-0xFF are never in the dump. |
| Announcement | `$A7,0,<count>,<start>,<data>` | the registers that just changed | After a write from us, the app or the panel (2.4). A schedule changed on the panel announces only its days register; the start and length, and any 0x00-0x1D change, show up only in the next read or boot dump. |
| Dedicated reads | `$G5`, `$G7`, `$G8`, `$G9` (2.5) | units, setpoint, heat mode, filter cycles | Same values as the registers, in the `$G` format. |

The firmware reads 0x3C-0x8B (8 reads) 15 s after it starts and every `settings_read_s` (600 s). Panel changes to filter cycles, Silent Time and No Heat Time (the spa announces only the days register, the start and length change silently) therefore show up in HA at the next full read; a separate re-read 20 s after a days announcement was removed on 2026-12-15 (schedules rarely change). It sends `$G0,0` and `$G7,0` every 60 s (`setpoint_poll_s`) and `$G0,0` every 5 s when no status arrived. It also takes every boot dump and announcement as it arrives.

#### How registers are written

There is no "write any register" command that is safe for everything. Use the dedicated command where there is one:

| Register(s) | Write with | Notes |
|---|---|---|
| 0x46-0x49 timeouts | `$T3` | |
| 0x51-0x52 | `$T6` | meaning unknown |
| 0x53 Serenity minutes | `$T7` | also starts Serenity |
| 0x5C clock format | `$S8` | |
| 0x5D heat mode | `$S4` | |
| 0x5E setpoint | `$S3` | |
| 0x5F-0x72 filter cycles | `$S5` (times), `$A9` (day masks) | `$T9` stored wrong masks once; see 2.6 |
| 0x73 units | `$S1` | **not** `$A9`: a raw write doesn't convert the setpoint |
| 0x54-0x58 silent time, 0x87-0x8B no-heat time, 0x59 Energy Interval, 0x74 rotate view, 0x75 language, 0x86 panel lock, 0x78-0x7C | `$A9,1,<count>,<start>,<data>` | The general write. The controller echoes the stored bytes with `$A7`; different bytes mean it changed or refused the value. |

Rules learned the hard way:
- **Write only registers you understand.** The app's no-heat screen wrote 0xEA-0xEE instead of 0x87 and the panel then misbehaved until the bytes were restored and the spa power-cycled (see 0xEA below).
- **One write at a time.** Wait for the `$A7` echo before the next write (the firmware waits `cmd_gap_ms` after every command).
- The firmware writes only the registers in the table above; it has never written 0x00-0x45, 0x80-0x85, 0x8C-0xE9 or 0xEF-0xFF.

#### Which registers change

Registers that change in normal use: 0x43 (a counter), 0x46-0x49, 0x51-0x58, 0x5C-0x75 (settings, schedules, setpoint), 0x78-0x7C, 0x86 (lock), 0x87-0x8B, 0x95 and 0x96-0x98 (date). Everything else has been constant in every read so far, apart from 0x06, 0x07, 0x09 and 0x1A-0x1D during the 2026-12-04 lockup (2.9). The 2026-12-12 overheat state set the same 0x06/0x07/0x09/0x1A-0x1D signature as the 2026-12-04 lockup (read 2026-12-12 14:43 and 2026-12-13 06:00, back to normal at 2026-12-13 10:41 after a power cycle); see [incident-2026-12-12-register-alert.md](incident-2026-12-12-register-alert.md). A change in any of those "constant" registers is worth a closer look; a local daily check compares all 256 against a baseline for exactly that.

#### Register map

Values in the "Now" column are a full read on 2026-12-04, spa in °F, normal state.

| Reg | Meaning | Now | Confidence |
|---|---|---|---|
| 0x00 | unknown | `02` | Unknown |
| 0x01-0x05 | unknown | `00` | Unknown |
| 0x06 | **unknown, but indicative of Heater Overheat** (also `01` in the 2026-12-04 lockup, 2.9) | `00`; `01` in the overheat state | Speculation |
| 0x07 | **unknown, but indicative of Heater Overheat** (see 0x06) | `00`; `01` together with 0x06 | Speculation |
| 0x08 | unknown | `01` | Unknown |
| 0x09 | **unknown, but indicative of Heater Overheat**; `00` while 0x06/0x07 are `01` | `01` | Speculation |
| 0x0A-0x0C | unknown | `00` | Unknown |
| 0x0D-0x0F | unused? | `FF` | Unknown |
| 0x10, 0x11 | unknown | `00 01` | Unknown |
| 0x12-0x19 | unused? | `FF` | Unknown |
| 0x1A-0x1D | **unknown, but indicative of Heater Overheat**: `03 08 0A FF` in the overheat state, back to `FF FF 08 02` after a power cycle, so live state rather than a saved log (a short list of codes or flags? not ASCII, not BCD) | `FF FF 08 02` | Speculation |
| 0x1E-0x20 | unused? | `FF` | Unknown |
| 0x21-0x27 | unknown | `00` | Unknown |
| 0x28-0x2F | unknown | `17 15 14 16 06 00 07 01` | Unknown |
| 0x30-0x42 | unknown | `FF 0A 00 00 00 05 0A 00 00 0A 15 34 07 00 01 06 02 03 02` | Unknown |
| 0x43 | a counter, meaning unknown (see above). Went 12, 18, 30, 66, 72, 78, 90 (decimal) on 2026-12-04, always in steps of 6, some of them without a restart | `5A` | Seen |
| 0x44-0x45 | constant `AA 55` (same bytes as the frame trailer) | `AA 55` | Seen |
| 0x46 | pump-high timeout, min | `0F` = 15 | Confirmed |
| 0x47 | pump-low timeout, min | `23` = 35 | Confirmed |
| 0x48 | unknown (set by `$T3`) | `1E` | Unknown |
| 0x49 | light timeout, min | `2A` = 42 | Confirmed |
| 0x4A-0x50 | unknown | `00 00 07 00 00 03 00` | Unknown |
| 0x51-0x52 | unknown (set by `$T6`) | `3C 05` | Unknown |
| 0x53 | Serenity minutes (set by `$T7`) | `01` | Confirmed |
| 0x54-0x58 | silent time: days, start hh mm, duration hh mm (BCD) | `7F 23 00 09 00` = every day 23:00 for 9 h | Confirmed |
| 0x59 | **Energy Interval**, minutes (hex): how often the spa runs the pump to check the water temperature (1.3). `F0` = 240 as shipped, `1E` = 30 | `F0` | Confirmed (2026-12-15) |
| 0x5A | unknown | `01` | Unknown |
| 0x5B | unknown | `00` | Unknown |
| 0x5C | clock format: `00` 12 h, `01` 24 h | `00` | Confirmed |
| 0x5D | heat mode: `00` Normal, `01` Economy, `02` Vacation | `00` | Confirmed |
| 0x5E | setpoint (°F, or °C x 2) | `56` = 86 °F | Confirmed |
| 0x5F-0x63 | filter cycle 1: days, start hh mm, duration hh mm | `2A 09 00 02 00` | Confirmed |
| 0x64-0x68 | filter cycle 2 | `7F 12 00 02 00` | Confirmed |
| 0x69-0x6D | filter cycle 3 | `7F 15 00 00 00` | Confirmed |
| 0x6E-0x72 | filter cycle 4 | `7F 18 00 00 00` | Confirmed |
| 0x73 | units: `00` °F, `01` °C | `00` | Confirmed |
| 0x74 | rotate view: `00` normal, `01` rotated; panel change announced | `00` | Confirmed (panel); writing it with `$A9` untested |
| 0x75 | language: `00` English, `01` Spanish, `02` French, `03` German, `04` Norwegian, `05` Italian (all set on the panel 2026-12-04) | `00` | Confirmed |
| 0x76-0x77 | unknown | `00` | Unknown |
| 0x78-0x7C | WiFi App Option Timer: days, start, duration (what it drives is unknown) | `00 00 00 00 13` = off | Seen |
| 0x7D | unknown | `00` | Unknown |
| 0x7E | WiFi module answered at boot | `01` | Inferred (7 boots) |
| 0x7F | unknown | `00` | Unknown |
| 0x80-0x83 | unknown | `32 32 32 32` | Unknown |
| 0x84-0x85 | unknown | `00` | Unknown |
| 0x86 | **lock** (see Panel locks below): `00` none, `01` panel lock, `02` temp lock, `03` menu lock (set in the panel menu 2026-12-04; each change announced at once, e.g. `$A7,0,01,86,02`). **Writable:** `$A9,1,01,86,00` -> `$A7,0,01,86,00` in 0.28 s cleared a menu lock (ESP32, 2026-12-04) | `00` | Confirmed (panel); write confirmed (ESP32) |
| 0x87-0x8B | no-heat time: days, start, duration (BCD); panel changes stored, not announced | `14 12 00 00 00` | Confirmed |
| 0x8C-0x94 | unknown | `00` | Unknown |
| 0x95 | unknown; announced as `00` around pairing and boot, and each time the panel menu is opened (seen 2026-12-04) | `00` | Unknown |
| 0x96-0x98 | a date, dd mm yy: `30 11 26` on the WiFi pairing day, `04 12 26` today. Possibly the date of the last clock set or power-up | `04 12 26` | Inferred |
| 0x99-0x9F | unused? | `FF` | Unknown |
| 0xA0-0xB3 | unknown; 0xA0 maybe equipment config. Pairs of `00 01` from 0xA6 | `1E 01 50 01 32 01 00 01 ...` | Unknown |
| 0xB4-0xBD | unused? | `FF` | Unknown |
| 0xBE-0xC7 | unknown | `00` | Unknown |
| 0xC8-0xFF | a repeating 6-byte record `01 01 00 15 24 08` (0xCE reads `08`, the only break in the pattern) | | Unknown |
| 0xEA-0xEE | inside that record. The app's no-heat screen (3:01 AM for 1:03, Mon/Wed/Fri) wrote `D9 D9 D0 F5 F5` here (`$A7,0,05,EA,...`) instead of 0x87-0x8B. Afterwards the panel misbehaved (most buttons dead, Menu toggled the jets); we restored `24 08 01 01 00`, power-cycled, and the panel worked again. **Don't use the app's no-heat screen.** | `24 08 01 01 00` | Seen (app) |

#### Panel locks (register 0x86)

The locks are mutually exclusive: 0x86 holds one value, so only one lock can be on at a time. What each lock blocks on the panel (tested 2026-12-04):

| 0x86 | Lock | Blocks | Still works |
|---|---|---|---|
| `00` | Off | nothing | everything |
| `01` | Panel | jets and temperature | the menu (so it can be unlocked from the panel) |
| `02` | Temp | temperature up/down | jets, light, menu |
| `03` | Menu | the menu | jets, light, temperature |

- Set from the panel menu, the controller announces the new value at once (`$A7,0,01,86,<nn>`).
- Written from the bus with `$A9,1,01,86,<nn>`; echoed as `$A7,0,01,86,<nn>` in about 0.3 s. Confirmed (ESP32): writing `00` cleared a menu lock.
- **If menu lock is on, there are only two ways to undo it:** from the ESP32 (one write of `00`, the firmware's Panel Lock select), or by power-cycling the spa and opening the menu while it is priming. The panel's menu can't be used otherwise, since it is the thing that is locked.
- Locks only affect the panel. Bus commands from the ESP32 (keys, setpoint, settings) still work with any lock on. Confirmed (ESP32, 2026-12-04).

Day mask (`<days>`), the first byte of each schedule (filter cycles, silent time, no-heat time):

![Schedule days (day mask) bit diagram](img/day-mask.svg)

| Mask | Bit | Name | Access | Reset | Description |
|---|---|---|---|---|---|
| 0x80 | 7 | Unknown | R/W | 0 | Never seen set. |
| 0x7F | 6-0 | D6-D0 | R/W | kept | One bit per day; 1 = the schedule runs that day. **D0 = Sunday, D1 = Monday, D2 = Tuesday, D3 = Wednesday, D4 = Thursday, D5 = Friday, D6 = Saturday.** Confirmed (app, 2026-12-03): Sunday only = `01`, Monday only = `02`, Saturday only = `40`, Mon/Wed/Fri = `2A`. Note the clock's day of week is different (Mon = 0). Kept through a power cycle. |

Values: `7F` = every day, `2A` = Mon/Wed/Fri, `01` = Sunday, `40` = Saturday.

### 2.8 The WiFi module

- ESP32-C3, plain HTTP to PubNub. App to WiFi module: `{"cmd":"$A0,0,07,!,AA,55"}`. WiFi module to cloud: the latest `$G0` plus the latest other frame, at most once a second. The pcaps contain the PubNub keys, so never share them.
- While the app is open it polls `$A4` and `$G2`/`$G3`/`$G5`/`$G7`/`$G8` about once a second. With the app closed it is silent on the bus.
- After a spa reboot (boot C, 2026-12-03) its first frame came 44 s after the `$F2` probe: an `$A4` sweep of 0x00-0x5A (~2 s per read), then `$G5`, `$G7`, `$G3`, `$G2` and `$G8` about every 30 s each. Seen.
- Serenity start is `$T7` (2.6). No ozone command appears in any capture.
- Packet captures of the WiFi module were taken Nov 12 and Nov 30 (not published: they contain the PubNub keys).

#### WiFi module messages of unknown use

The Waterway WiFi module (or its app) sends these, and what they are for is not known. The ESP32 does not count them as Unknown Messages; it logs `WiFi Module $nn message ignored` at DEBUG.

| Message | Seen |
|---|---|
| `$G3,0` | Polled by the app about every 30 s; the reply has always been `00`. |
| `$I0,0` | The app's "Reset" button; no reply and no visible change. |
| `$T6,1,<a>,<b>` | Writes registers 0x51-0x52; what they control is unknown. |
| `$F1,0` | Twice, during pairing attempts. |

These WiFi module messages are ignored and not counted too, but their use is known (2.5 and 2.6): `$G5` (units), `$S1`, `$S4`, `$S5`, `$S8`, `$T3`, `$T7`, `$T9`, `$A9`.

### 2.9 Panel lockup on 2026-12-04

What happened, in order (times MST):

0. The panel worked normally on the evening of Dec 3 and was misbehaving the next morning. HA's history shows **no spa restart overnight**: the 0x43 counter stayed at 12 and "Last Spa Boot" stayed at Dec 3 4:38 PM until the deliberate power cycle at 11:24, Bus Active never went off, and priming never came on. The ESP32 itself ran without a restart from 8:30 PM to 9:55 AM (firmware installs at 9:55 and 10:33 restarted only the ESP32). Overnight it sent only its usual traffic: status polls every 5 s, register reads every 5 and 30 minutes, and at most an hourly clock correction. So whatever changed did so without a reboot.
1. 10:17-10:23: normal use from HA (setpoint, light, jets).
2. By 11:23: the owner found **panel lock** on. Nobody had set it on purpose, and we know no bus command for it.
3. 11:24 and 11:25: two boot sequences 40 s apart (the power cycle, then possibly the panel's own start-up). At each, the ESP32 sent the clock (`$S6`) during priming, 20 s after the boot dump, because the clock read "not set".
4. 11:26: full register read with the lock on (the "locked" column below).
5. 11:29: priming ended. The panel buttons then misbehaved; the bus shows Jet 1 stepping off/low/high every 0.5-1 s for about 30 s.
6. 11:31: another boot, another `$S6` during priming. Status polling and clock sync were then turned off in HA, so the ESP32 sent nothing.
7. A boot with JP18 unplugged, then one at 11:47 with it plugged in and the ESP32 silent. On that boot priming ended after 5 s and the setpoint stepped down 97 -> 86 °F, about one step a second.
8. 12:00: full register read; the panel was working again.

Registers that differed between the two reads (setpoint and 0x43 counter changes left out):

| Reg | Locked / misbehaving (11:26) | Normal (12:00) | Normal boot dump, earlier day |
|---|---|---|---|
| 0x06 | `01` | `00` | `00` |
| 0x07 | `01` | `00` | `00` |
| 0x09 | `00` | `01` | `01` |
| 0x1A-0x1D | `03 08 0A FF` | `FF FF 08 02` | `FF FF 08 02` |

**Update 2026-12-13:** the same signature appeared on 2026-12-12 in a spa that showed "Heater Overheat" on the panel, with `$G0` mode bit 1 set. The 2026-12-04 lockup may therefore also have been an overheat latch (the panel showed a lock; whether it showed Heater Overheat then is unknown). Treat 0x06, 0x07, 0x09 and 0x1A-0x1D as unknown, but indicative of Heater Overheat.

**Speculation (2026-12-04, before that):** 0x06 and 0x07 may be lock-related. In the 11:26 read the panel still showed its lock while 0x86 (the lock setting, see Panel locks) was `00`, so whatever the panel showed was not the normal lock setting; 0x06/0x07 = `01` are the only candidates found. Setting temp lock from the panel menu later that day changed only 0x86 (`00` -> `02`, announced at once; panel lock = `01`, menu lock = `03`, and `$A9,1,01,86,00` from the ESP32 unlocks), not 0x06/0x07, so the lock setting itself lives in 0x86. 0x09 may be a matching "enabled" flag. 0x1A-0x1D may be a short history (error codes?). Waterway's documented way out of a panel lock is to power-cycle and use the menu during priming.

**Firmware bug found afterwards:** ESPHome template switches run their off action at every ESP32 start-up (default `restore_mode`). So each ESP32 restart from the build with the Serenity switch onwards sent `$T7,1,01,02` (Serenity for 1 minute, which is why 0x53 reads `01`), and the Enable Hot Tub Control switch came up off. The ESP32 restarts that day were firmware installs, not spa boots, and the overnight build had no Serenity switch, so this doesn't explain the overnight change. Fixed with `restore_mode: DISABLED` on every switch that sends something.

**What it was not:** the ESP32 never writes 0x00-0x1D, and on the boot in step 7 it sent nothing at all. What it did send on the earlier boots was the clock set during priming, plus status polls and reads. Whether the clock set during priming upsets the panel is not settled; the "Enable Hot Tub Control" switch (listen only) exists to test this kind of thing.

---

## 3. Still unknown

- `$G0` field 1, field 5 bit 0x10, field 7 bits 6 and 2; how Serenity's 0x50 splits. (The two heating bits are the heater's two stages, 2.4.)
- Registers 0x00-0x45 (0x06/0x07 and 0x1A-0x1D changed during the 2026-12-04 lockup, 2.9; the lock itself is 0x86).
- Why `$G0` came in 25-30 min waves with no WiFi module (probably pump-on periods, see "When status frames are sent").
- `$G1` fields, `$G3`, `$H3`, `$I0` (app Reset, effect unknown), `$F1`. 
- Registers 0x48, 0x51-0x52, 0x78-0x7C, 0x95, 0x96-0x98, 0xA0-0xB3.
- What caused the 2026-12-04 panel lockup (2.9).
- An ozone command (none in any capture; the spa runs ozone on its own schedule, so the firmware only reports it). Serenity: found, `$T7` (2.6).
- One unexplained ~6-hour overnight bus silence (2026-10). Possibly a long gap between `$G0` waves.

## 4. Hardware history

| Date | Setup | Result |
|---|---|---|
| Sep-Nov | ESP32 with auto-direction RS-485 (receive only), then the U094 on the RJ-45 pairs and JP18 | Receive worked; transmit never accepted (one GREEN-pair success, see neo-top-panel.md) |
| Nov 30 | U094 on JP18; tried parity, preamble, terminator, timing and the `$F2` answer | Nothing helped; our frames were byte-identical to the WiFi module's |
| Nov 30 | Measured idle A-B: 0.06 V with the WiFi module plugged in, 3.87 V without | Auto-direction boards only drive "0"s; "1"s rely on 4.7 k bias, which the WiFi module's load swamps |
| Dec 2 | MAX3485 with EN driven by the ESP32 (plus the TX/RX label swap) | **Every command works** |
| Dec 3 | WiFi module unplugged (boot A) | Commands still work |

## 5. Design decisions (2026-12-03)

- **Wait until priming finishes to transmit (switch, default off):** when on, only `$G0` status polls go out until the `$G0` mode bit 0 (priming) is clear and `prime_wait_s` (10 s) has passed. Settings reads, the `$G7`/`$G2` polls, the clock set and HA commands wait (commands are dropped with a log line). Until the first `$G0` arrives the state is unknown, so it holds too.
- **Poll, don't imitate the WiFi module.** The ESP32 sends `$G0,0` every 5 s when no status arrived, `$G7,0` once a minute and `$G2,0` every 5 minutes (all set at the top of the YAML). We don't answer `$F2` ourselves: a missed boot (ESP32 down, or starting late) would lose it, and boot A showed it isn't needed.
- **The ESP32 is powered from the spa (JP18, see 2.2)**, so it may miss the boot dump. Nothing may depend on catching it:
  - Clock: with Sync Spa Clock on, set when the ESP32 starts, when `$G2` shows day 09, and at an hourly check if it has drifted.
  - Status: polling.
  - Settings: read with `$A4` 15 s after start-up and every 10 min (see "Periodic settings check").
  - Only one `$A4` read is ever outstanding (the reply carries no address): the next goes out after the reply or a 1 s timeout, and stray replies are dropped.
- **Never send a control or setting that wouldn't change anything.** The firmware compares with the spa's current state first.

## CalSpas manual findings (2026-12-14)

Source: CalSpas manual LES746L (2021), as read by the owner (pages 12-20, printed 10-18, plus p.20 "NEO Settings for
Cold Climates"). I could not open the PDF myself; these are the owner's findings, not checked against the manual.

- **Energy Interval:** panel menu item (menu order: Silent Time, Energy Interval, Cleaner Cycle). Sets how often, in
  minutes, the spa wakes to check the water temperature. The manual says it is "only available for Non-Circ systems".
  Cold-climate advice (p.20): set it to 15 minutes, with Standard heat mode, so the spa "checks the temperature every
  15 minutes to maintain the Set Temperature". It is register 0x59 (confirmed 2026-12-15, see 1.3).
  the owner never changed it before then, so `F0` (240 min) is probably the factory default.
- **Other settings registers (this dump):** Silent Time 0x54-0x58 (`7F 23 00 09 00`), device timeouts 0x46-0x49
  (`0F 23 1E 2A` = 15, 35, 30, 42 min, set with `$T3`; not the manual defaults), `$T6` registers 0x51-0x52 (`3C 05`,
  meaning unknown, a Cleaner Cycle candidate). No register is known for Cleaner Cycle.
- **Error screens** (all "Press RETURN to clear"): Plumbing Error, Insufficient Flow, Low Flow; Water Overheat at
  110 F / 43 C ("wait for water to cool"); Heater Overheat at 118 F / 48 C ("wait to cool, check enough water flow
  through the heater"); Potential Freeze: all jets and blowers turn on automatically when sensor 1, 2 or 3 detects low
  temperature and shut off when all three reach the desired temperature; Sensor 1/2/3 open or short.
- **Priming mode** ends with RETURN, a TEMP (up/down) press, or after 4 minutes of inactivity.
- **Panel sleep:** the panel sleeps after 60 minutes and polls the water temperature when woken. Changing the set
  temperature makes the pump run to get an accurate reading.
- **Heat modes:** Standard (we call it Normal); Energy Saving (we call it Economy; reduces polling for water temperature); Vacation (set temperature 60 F).
  Special Temp 105/106 F is a one-time boost.
- **Device timeouts (defaults):** light 60 min, blower 15, jet low 60, jet high 15. Maximums: light 4 h, pump high and
  blower 1 h, pump low 2 h.
- **Panel icons:** Filter cycle 1-4, polling cycle "P", heater start-up.
- **Other menu items:** panel lock cancel procedure, Reset Wi-Fi, Service mode, Demo mode.
- **Filter cycles:** defaults FC1 8:00 AM for 2 h and FC2 8:00 PM for 2 h; FC3 and FC4 off; 15-minute increments.
  A purge cycle runs when the FC1/FC2 duration is zero.
- **Heating needs flow:** the heating system only works with proper water flow; a dirty filter makes the heater and
  pump work harder.

## Learning Mode and cycle accessories (2026-12-14)

- **Panel presses on JP18:** a key pressed on the spa's own panel sends nothing on JP18. The only visible effect is the `$G0` status change (and `$A7` for settings). `$A0,0,<key>` is what the ESP32 or the app sends *to* the controller. So Learning Mode shows the effect of a press, not the press itself; the Learn Note (typed by hand) labels it.
- **Learning Mode** (switch, config category, off at boot): sends only `$G0,0` every 2 s (`learn_poll_s`; every 15th is `$G7,0`), no commands, reads or clock writes. Logs each `$G0` frame with a change outside `learn_ignore_masks` (at INFO), then per changed field `LEARN MODE: Noticed change in $G0 status, field N changed from a to b. Bits changed: 0xNN` (reply to its own request) or `LEARN MODE: Received message: <type>, ...` (sent by the spa itself); other frame types the same way, `$A7` compared per register, `$G2` not at all. A Learn Note recalls what changed last time. Start with the setpoint well below the water temperature, pumps, recirculation and light off, and no filter cycle running.
- **Jet 1 accessory** (`accessory.yaml` + `accessory_switch.yaml` or `accessory_fan.yaml`, chosen by the compile option `show_pump1_as_multispeed_fan`): `$G0` field 3, mask 0x03: 0 off, 1 low, 2 high (3 never seen). Option false: one Jet 1 switch = High only (Low is "Recirculation Active"). Option true: Jet 1 Fan (0/50/100 %), Jet 1 Low, Jet 1 High. Changing state presses key 0x00 once, waits 1.5 s for the status frame, and repeats until the target state shows (max 4 presses).

## Registers 0x43 and 0x7E: what we know (2026-12-15)

Both used to have an HA entity. Both were removed on 2026-12-15 because neither tells the user anything and nothing in the firmware depends on them.

**Register 0x43, "Spa Counter" (entity `sensor.outside_hot_tub_spa_counter_0x43` removed)**
- A counter of unknown meaning. It rises in steps of 6: on 2026-12-04 it read 12, 18, 30, 66, 72, 78, 90 (decimal). It rises at power-ups, and also with panel menu use, some of the rises with no restart.
- Seen: a boot dump on Dec 3 had 0x43 = F4 (was EE: +6). The counter stayed at 12 through the night of Dec 3 to 4 although the panel misbehaved, so it did not show a restart (see 2.9).
- History: the first beta (commit `50b33d4`) treated it as a boot counter, to set "Last Spa Reboot". Commit `25f8a7b` renamed it "Spa Counter" once that proved wrong.
- How it is read: as part of the settings read (`$A4` of 0x3C-0x8B) at start-up and every 10 min. Last Spa Boot comes from other evidence (clock weekday 9 and the register dump).
- The firmware only writes a DEBUG log line when it changes: `Register 0x43 counter <old> -> <new>`. There is deliberately no HA entity for it.

**Register 0x7E, "WiFi module flag" (entity `binary_sensor.outside_hot_tub_wifi_module_present` removed)**
- Observed: 0x7E = `00` after boots without a WiFi module answer, and `01` after boots where the real WiFi module answered the spa's `$F2,0` probe (`$F2,0,6E`). Seen over 7 boots; the meaning is inferred, not confirmed.
- We do not set or fake it. The ESP32 on JP18 does not answer the `$F2,0` probes, and the spa accepts commands and answers polls anyway, so the flag is not needed here.
- It could still matter in some way we do not understand (for example for a feature that only a real WiFi module uses). Nothing is claimed beyond what is listed above.
- Nothing in the firmware reads it.

## Periodic settings check (every 10 min)

The firmware re-reads the spa's settings block on a timer. The interval is the substitution `settings_read_s` (600 s = 10 min) in the settings block at the top of `esphome-neo-core.yaml`; the first read runs 15 s after start-up (`startup_read_s`).

**What it reads:** registers 0x3C-0x8B as 8 `$A4,0,0A,<start>` reads of 10 registers each (starts 3C, 46, 50, 5A, 64, 6E, 78, 82), one at a time through the read queue. That block holds the user settings: device timeouts (0x46-0x49), Silent Time (0x54-0x58), Energy Interval (0x59), setpoint (0x5E), heat mode (0x5D), Filter Cycles 1-4 (0x5F-0x72), units (0x73), rotate display (0x74), language (0x75), panel lock (0x86) and No Heat Time (0x87-0x8B), plus the counter at 0x43 (not a boot counter; logged at DEBUG only). Registers 0x06/0x07/0x09/0x1A-0x1D are outside this block (the daily register check covers them). The read costs 8 short request/reply pairs, about 650 bytes per 10 min (estimated from frame lengths, not measured).

**Why it exists, and what was learned**
- **The spa does not announce everything (Confirmed, Dec 3).** `$A7` announces setpoint, heat mode, units, timeouts, 12/24 h, rotate and language, from any source including the panel. A panel change to a schedule (Filter Cycles, Silent Time, No Heat Time) announces only the days register (0x5F, 0x64, 0x69, 0x6E, 0x54, 0x87); the start time and length change silently. Example: 2026-12-03 13:35:20, `Register update: filter 1 days = 01`, nothing for the times. The periodic read is the only way HA learns of those edits.
- **Announcements can be missed (Assumed, by design).** If the ESP32 was down, rebooting or busy when an announcement went by, nothing repeats it. The next read puts HA back in sync.
- **Start-up needs a fill.** After a boot the ESP32 knows no setting until it has read them, and the number, date-time and schedule entities are built from that copy.
- **Panel schedule changes can take up to one interval to appear.** A separate re-read 20 s after a days announcement existed until 2026-12-15 and was removed (owner: schedules rarely change, not worth the extra reads). Changes made from HA appear within about 1 s because every write is read back about 1 s later.
- **One read at a time.** The `$A4` reply carries no address, so a read goes out only after the previous reply or `read_timeout_ms`. Overlapping reads gave bogus values on 2026-12-08.
- **Fallback.** If `$A4` never answers, the firmware reads `$G8` and `$G9,0,1|2` instead.
- **Trade-off.** A shorter interval shows panel schedule edits sooner but adds bus traffic; a longer one does the opposite. 10 min was chosen as the compromise and kept on 2026-12-15 (hourly was considered).
- **History.** On 2026-12-14 the owner asked to merge the earlier 5 min and 30 min reads into this single 10 min read. The full 256-register read is done once a day by the 6 AM `regwatch` cron, for the development period.

## Pipe freeze protection (2026-12-16)

`pipe_freeze.yaml`, built when `pipe_temp_sensor` names a Home Assistant sensor (degrees F). Every 10 s: protection on, pipe temperature valid and below the trigger (default 50 F), bus OK, control enabled, not Learning Mode or priming, and Jet 1 off by `$G0` -> one `$A0,0,00` key press (off -> low). Runs during Silent Time. No other frame is sent; the spa's heater and jet timer do the rest. After Jet 1 stops it waits `pipe_freeze_cooldown_min` (5) before pressing again. Not yet tested on the spa: a press to Low during Silent Time, and how long Low runs.

## Freeze Warning (2026-12-15)

Binary sensor "Freeze Warning" (device_class problem). On when the spa's water temperature reads below `freeze_warn_f` (55 F); off again at `freeze_clear_f` (57 F) or above, so it does not flap. Both are in the settings block. It uses the firmware's internal water temperature, which is always in F whatever the panel shows. With no valid reading (bus silent) the state is left as it was and it never turns on. A WARN line is logged when it turns on and an INFO line when it clears. It counts as a Critical Hot Tub Alarm; all alarms and their levels are listed in the README ("Alerts").

**Limit (important):** the spa's temperature reading freezes while the pump is off (README, "Temperature lag"). So the sensor only sees cooling after a pump has run: a filter cycle, an Energy Interval run, heating, a jet, or the spa's own freeze protection (the manual says the spa runs the jets by itself when it gets cold; the manual's exact trigger is not confirmed here). A tub that cooled while idle shows up at the next run, up to one Energy Interval later. A pump that starts with cold water in the pipes can briefly read low (09:00 on 2026-12-15 read 69 F against a tub near 100 F), so a low reading right after a pump starts is not proof the tub is that cold. The thresholds (55 on, 57 off, set by the owner 2026-12-15) are deliberately well above freezing because the spa can sit off for hours, the air can be far below zero and the pipes can be colder than the sensor. The Energy Interval is set low so the pump (and a fresh reading) comes often.

Temp Stuck was removed on 2026-12-15 (replaced in purpose by the Heater Overheat bit; it also stayed on for 11 hours whenever the water sat above the setpoint with the pump off).

## Settings reference (what each setting does)

HA/ESPHome entities have no hover-text field, so the same one-line descriptions are YAML comments ("What it
does:") above each entity in `esphome-neo-core.yaml`.

| Setting (HA entity) | What it does | Register / command |
|---|---|---|
| Hot Tub (climate) | Setpoint, 60-104 F; presets Normal / Economy / Vacation = heat mode; the spa heats by itself; heating status = real heater bit | 0x5E, `$S3`; 0x5D, `$S4` |
| Energy Interval | How often the spa runs the pump to check the water temperature, 15-240 min (shipped at 240; the owner uses 30) | 0x59, `$A9` |
| Temperature Units | F or C | 0x73, `$S1` |
| Heat Mode | Normal, Economy (polls water temp less), Vacation (60 F) | 0x5D, `$S4` |
| Panel Lock | none / panel / temp / menu | 0x86 |
| Language | Panel language | 0x75 |
| Rotate Display | Panel display rotated 180 degrees | 0x74 |
| Filter Cycle 1-4 Start / Length | Daily filter cycles (manual default FC1 8:00 AM 2 h, FC2 8:00 PM 2 h, FC3/FC4 off) | 0x5F-0x72 |
| Silent Time Start / Length | Quiet period: pumps and ozone off | 0x54-0x58 |
| No Heat Time Start / Length | Heater blocked | 0x87-0x8B |
| Serenity | Timed quiet mode | `$T7` (0x53) |
| Device timeouts (no entity yet) | Auto-off for pump high/low and light | 0x46-0x49, `$T3` |
| Light, Jet 1, Jet 2 | Panel keys | `$A0` |
| Change Filter Now (button), Filter Last Changed (config date), Filter Change Frequency (days, default 180), Filter Change Required (problem sensor) | Filter change reminder, kept in the ESP32 only | ESP only |
| Reset To Factory Default (button), Confirm Factory Reset (switch, off by itself after 30 s) | Factory reset. **Command unknown**: `factory_reset_command` is `UNCONFIRMED`, so the button only logs `PRETEND: factory reset` and sends nothing | Unknown |
| Learning Mode, Learn Note | Sends status requests only; logs what changed (see "Learning Mode") | `$G0`, `$G7` |
| Enable Hot Tub Control | Master switch: off = send nothing | ESP only |
| Sync Spa Clock (switch) | Keep the spa clock set from HA (see Set Date/Time) | `$S6` |
| Log Level, Restart ESP32 | ESP32 only | |

## 6. To-do

- Factory reset: the command is unknown, so the button sends nothing (`factory_reset_command: UNCONFIRMED`). Waiting for the owner.
- Device timeouts: factory reset the spa, then re-test the `$T3` mapping and units (raw 15, 35, 30, 42 min vs the manual defaults: light 60, blower 15, jet low 60, jet high 15).
- Unknown panel commands: Cleaner Cycle register, Service mode, Reset Wi-Fi, Demo mode, the RETURN key code.
- Static photo of the tub as the card background.
- Filter-cycle day-mask (`$T9`) format is not settled; the owner to work with Claude to settle it (T9 from the ESP is unreliable; the read-back currently does not compare it). Reminder set for about Dec 24.
- **Special Temp** (one-time boost to 105 or 106 °F from the panel menu, then back to the normal setpoint): so far it can only be set on the panel. Setting it sends nothing on the bus, `$S3` above 104 is silently ignored (105 and 108 tried, no `$A7`), and full reads of 0x00-0xFF with it on showed no change (2026-12-04). Still to check: whether a boost really heats past 104 (start one with the water near 104 and watch the water temperature and heater bits), and whether the boost target is in registers above 0xFF.
- Raw writes to the setpoint (0x5E) and heat mode (0x5D): untested. `$S3`/`$S4` are used instead; a raw setpoint write probably skips the 104 °F limit, so don't try it on a tub in use.
- Other tubs: another owner reports pump 2 = key `01` + `<pumps>` bit 2 (0x04); the firmware now takes these as `pump2_key`, `pump2_status_field`, `pump2_status_bitmask`. Waiting for that owner to confirm it works.
