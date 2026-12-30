# Waterway NEO 1500 Protocol

> **Development work in progress.** This document is updated as the protocol is worked out; some details are still unconfirmed (see the confidence labels and section 4).

This protocol decode was performed on a Waterway NEO 1500 controller in a CalSpas tub by sniffing communication between the Waterway WiFi module 775-0504 and the controller using a Y-cable connected to JP18.

The RJ-45 topside panel communication is covered separately in [neo-top-panel.md](neo-top-panel.md) however this is incomplete as that route was abandoned.



**Confidence labels**

| Label | Meaning |
|---|---|
| **Confirmed (ESP32)** | We sent it and the controller's reply proved it worked. |
| **Confirmed (app)** | The Waterway app sent it through the WiFi module and the controller answered |
| **Confirmed (panel)** | Seen on the RJ-45 panel cable when a panel button was pressed. |
| **Inferred** | Fits every log so far, not tested directly. |
| **Unknown** | Seen, meaning not worked out. |

---

## 1. Introduction

### 1.1 Electrical

| Property | Value |
|---|---|
| Signalling | RS-485, half duplex, A/B pair + ground |
| Serial | 9600 baud, 8N1 (parity sweep 2026-11-30: None = clean, Even/Odd = all errors) |

**Auto-direction transceivers do not work here** (U094 / CA-IS3082W, Atomic RS485 Base, MAX13487E). They only drive "0" bits and rely on bias resistors for "1" bits. The WiFi module loads the pair with about 200-300 ohm, so idle A-B collapses to about 0.06 V and the controller can't read our "1"s. A MAX3485 with its enable pin driven by the ESP32 worked on the first try.

### 1.3 Notes

- Jet 1 is a two-speed pump (Jet 2 may also be two-speed in some configurations). Jet1 Low speed is commonly called "recirculate" because that's all it does. Control over Jet on low is limited, in most cases its controlled by the spa itself. For example, it's not possibleto heat without recirc running, as that would overheat and damage the heater.
- In some tubs, Pump 2 is referred to as an "Option" pump. Other times it is just "Pump 2". The configuration is set by the manufacturer at build time.
- Generally speaking, the code and docs say "pumpX"; "JetX" are the names on the Home Assistant entities only and may not map exactly in some cases. Tub configurations vary between models, so the pumps are set by three substitutions (in the wrapper):
-  `pump2_panel_button`,  `pump2_status_field`, and `pump2_status_bitmask`. Be sure to edit them as needed for your configuration

**Energy Interval** Every X minutes (as set in the spa configuration) the spa runs Jet 1 on low for about 60 s, with no ozone, no Jet 2 and no light, to get a fresh water temperature. The heater will start if needed to reach the setpoint. If not heating, and not in a Filter Cycle, the spa will not check the temperature until the next Energy Interval.  This is the Neo spa design, not this interface.  The Neo manual suggests 15 minutes for cold climates where the temp could be dropping quickly.  In warmer climates, an hour or more is fine.

---

2. JP18 (WiFi bus)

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

### 2.3 The WiFi module

- ESP32-C3, plain HTTP to PubNub. App to WiFi module: `{"cmd":"$A0,0,07,!,AA,55"}`. WiFi module to cloud: the latest `$G0` plus the latest other frame, at most once a second. The pcaps contain the PubNub keys, so never share them.
- While the app is open it polls `$A4` and `$G2`/`$G3`/`$G5`/`$G7`/`$G8` about once a second. With the app closed it is silent on the bus.
- After a spa reboot (boot C, 2026-12-03) its first frame came 44 s after the `$F2` probe: an `$A4` sweep of 0x00-0x5A (~2 s per read), then `$G5`, `$G7`, `$G3`, `$G2` and `$G8` about every 30 s each. Seen.
- Serenity start is `$T7` (3.3). No ozone command appears in any capture.
- Packet captures of the WiFi module were taken Nov 12 and Nov 30 (not published: they contain the PubNub keys).

#### WiFi module messages of unknown use

The Waterway WiFi module (or its app) sends these, and what they are for is not known. The ESP32 does not count them as Unknown Messages; it shows them as a normal RX line in the log.

| Message | Seen |
|---|---|
| `$G3,0` | Polled by the app about every 30 s; the reply has always been `00`. |
| `$I0,0` | The app's "Reset" button; no reply and no visible change. |
| `$T6,1,<a>,<b>` | Writes registers 0x51-0x52; what they control is unknown. |
| `$F1,0` | Twice, during pairing attempts. |

These WiFi module messages are ignored and not counted too, but their use is known (3.2 and 3.3): `$G5` (units), `$S1`, `$S4`, `$S5`, `$S8`, `$T3`, `$T7`, `$T9`, `$A9`.

---

## 3. Communication Protocol

### 3.1 Frame format

```
<type>,<F0>,<F1>,<F2>,<F3>,etc...,!,AA,55<CR>
```

Commands and responses are ASCII text. Commas are real bytes (0x2C). `$` starts a frame, `<CR>` (0x0D) ends it. No `\n`, no preamble.

`type` is a message type. It's a dollar sign followed by a capital letter followed by a number. Example: `$G0` or `$A7`

F0 is always either "0" or "1". It is *usually* `0` on status, reads and simple commands, and *usually* `1` on settings writes but I found some exceptions. It's root use is unknown. 

A variable number of fields follow the type (F0, F1, F2, F3, etc), which is dependent on the message type and purpose

`!,AA,55` is a fixed trailer on every frame. **No checksum is used**. *This trailer is omitted from command documentation for brevity, but every message sent or received requires it.*

The type is not numbered. The fields after it are F0, F1, F2, F3, etc., up to the trailing `!,AA,55`, which is not numbered either. Example: in `$G0,0,00,01,80,90,62,00,!,AA,55` the type is `$G0`, F0 = `0`, F1 = `00`, F2 = `01`, F3 = `80`. The firmware, Learning Mode and the `*_status_field` substitutions use these numbers, so you may see them in the code.

**Encodings differ per message, the biggest gotcha:**
	Some fields are Hex, some are Decimal, some are BCD. This is explained in each message type.

```
Examples:
	$A0,0,07,!,AA,55
	$G0,0,00,01,80,90,62,00,!,AA,55
	$S5,1,F2,T,18,45,D,01,30,!,AA,55
```

Raw bytes of a real frame, `$A0,0,07,!,AA,55\r`:

```
24 41 30 2C 30 2C 30 37 2C 21 2C 41 41 2C 35 35 0D
$  A  0  ,  0  ,  0  7  ,  !  ,  A  A  ,  5  5  CR
```

### 3.2 Controller Broadcasts

Sent by controller periodically

#### `$G0` Status Update

Advertises the spa's current status.

**When:** 

- Every 1-3s while recirculation pump is running. 

- Right after any command
- In reply to a `$G0,0` Request. 
- Not sent when pump is off. 

`$G0,<F0>,<F1>,<F2>,<F3>,<F4>,<F5>,<F6>`

*See `$G0 GET Status` below for detail*

#### `$G2` Clock

Advertises the spa's current date & time

**When:** Once at boot, right after every Set Date/Time, and in reply to `$G2,0`.

```
$G2,0,<F1>,<F2>,<F3>,<F4>,<F5>,<F6>,<F7>
```
Example: `$G2,0,26,12,02,02,21,15,00,!,AA,55` = 2026-12-02 21:15:00, Wednesday.

| Field | Format | Description |
|---|---|---|
| `<F1>` | decimal | Year, 2 digits (`26` = 2026) |
| `<F2>` | decimal | Month, 01-12 |
| `<F3>` | decimal | Day, 01-31 |
| `<F4>` | decimal | Day of week: Monday = 00 ... Sunday = 06. **`09` = clock not set since power-up** <br />(once thought to be a constant; it isn't. It's more like a flag to indicate "Clock is not set") |
| `<F5>` | decimal | Hour, 00-23 |
| `<F6>` | decimal | Minute |
| `<F7>` | decimal | Second |

#### `$G1` Controller broadcast, purpose unknown

*SUSPECTED, BUT UNCONFIRMED*

**When:** once at boot, right after the first `$G2`.

`$G1,0,<F1>,<F2>,<F3>`

<F1-F3> = 3 byte string

Example: `$G1,0,02,C0,51` (current board; the old board sent `06,C0,80`). Fields and purpose unknown (an ID, a button-to-hardware map, or a list of installed accessories are all possible).

#### `$A7` Register announcement

**When:** two cases.

1. **Boot dump:** once at boot, seven frames covering registers 0x00-0xB3 (with gaps, see 3.5).
2. **Announcement:** whenever a setting changes, whoever changed it (our command, the app, or the panel). The controller announces the new value of each changed register so the panel and WiFi module can update their copies. A **single-register announcement** is one register (count `01`), e.g. after a setpoint or heat-mode change. Schedule changes are announced as 4- or 5-register frames. `$A7,0,01,95,00` also repeats during pairing and while someone is using the panel menus (meaning unknown).

```
$A7,0,<count>,<start reg>,<data>     (hex)
```
Fields: 

`<count>` = length
`<start reg>` =  `5D`
`<data>` = `01`

| Example | Means |
|---|---|
| `$A7,0,01,5E,66` | single register: setpoint (0x5E) is now 102 °F |
| `$A7,0,01,5D,01` | single register: heat mode is now Economy |
| `$A7,0,05,87,7F23150830` | 5 registers from 0x87: no-heat schedule |
| `$A7,0,19,5F,7F080102007F2002...` | boot dump: 25 registers from 0x5F (filter cycles) |

#### `$H6` Acknowledge Setpoint

**When:** about 120-200 ms after the controller announces a **new setpoint**. So far only after setpoint changes; not seen after heat mode, filter or units changes.

`$H6,0,00,!,AA,55`

- **Sender: the panel.** It still arrives with the WiFi module unplugged (boot A). Our guess is that the panel confirms it has updated its display.
- With the WiFi module plugged in, the WiFi module may also send one; we can't tell the two apart on the wire.

#### `$H3` (new, unknown)

**When:** seen twice unprompted on Dec 3, at 1:15 AM and 6:30 AM, each just before a `$G0` wave. Both are filter-cycle starts: 6:30 AM is cycle 1, and 1:15 AM is cycle 3 (moved there on the panel; the change was never announced on JP18, only seen in the boot dump and `$G9`).

`$H3,0,01,32,!,AA,55`. Meaning unknown. Possibly a filter-cycle or schedule event.

#### `$F2`, `$F1`

`$F2,0`: the boot probe (section 3.5). `$F1,0`: seen twice during pairing attempts on Nov 30, meaning unknown.

### 3.3 ESP32 Broadcasts

Sent by ESP32 periodically

| What                             | When                                                         |
| -------------------------------- | ------------------------------------------------------------ |
| `$G0,0`                          | after 5 s without a status frame; and once every 60 s whatever else arrived; and after every command (see below) |
| `$G7,0`                          | every 60 s                                                   |
| `$G2,0`                          | 10 s after the reply to the first status poll of a start-up, then 5 min after the last poll; 12 s after a clock set (see 6. Polling) |
| `$A4` reads, 0x3C-0x8B (8 reads) | 15 s after start-up and every 10 min                         |
| Read-back of a write             | about 1 s after every write, see below                       |





### 3.4 GET Commands

- Sent by ESP32 to controller to read a setting
- The controller answers these, believing them to be coming from the WiFi app. Replies come within about 40-220 ms. In the replies below, `<nn>` is one hex byte and `<..>` fields are described in the Returns column.
- Settings with no `$Gn` read (Ex: 12/24 hr mode, no-heat time, silent time, timeouts, WiFi module flag) are read with generic register read `$A4`. Eight `$A4` reads cover every known register: `3C`, `46`, `50`, `5A`, `64`, `6E`, `78`, `82`. The full sweep is 19 reads (00 to B4, about 45 s).

#### `$G0` Get Status
Request the current spa status.
Send: `$G0,0`
Expected Reply: `$G0,0,<F1>,<F2>,<F3>,<F4>,<F5>,<F6>`

Example: `$G0,0,00,01,80,90,62,00,!,AA,55` = normal, Jet 1 low, light on, heating, 98 °F, no filter cycle.

| Field | Name       | Format | Description                                 |
| ----- | ---------- | ------ | ------------------------------------------- |
| F1    | `<mode>`   | bitmap | Mode: Priming and Serenity, see below       |
| F2    | `<pumps>`  | bitmap | Pump state, see below                       |
| F3    | `<acc>`    | bitmap | Light and ozone, see below                  |
| F4    | `<heat>`   | bitmap | Heater, at-temperature and Jet 2, see below |
| F5    | `<temp>`   | hex    | Current water temperature, see below        |
| F6    | `<filter>` | bitmap | Filer & Heat, see below                     |

- The ESP32 listens and updates it's internal variable and HA entities whenever this is received

##### **`F1: (mode)`**

| Mask | Bit  | Name      | Access | Reset | Description                                                  |
| ---- | ---- | --------- | ------ | ----- | ------------------------------------------------------------ |
| 0x80 | 7    | Unknown   | R      | 0     | Never seen set.                                              |
| 0x40 | 6    | SERENITY  | R      | 0     | Serenity mode. Always set together with bit 4.               |
| 0x20 | 5    | Unknown   | R      | 0     | Never seen set.                                              |
| 0x10 | 4    | SERENTITY | R      | 0     | Serenity mode. Always set together with bit 6. Why it takes two bits is unknown. |
| 0x0C | 3‑2  | Unknown   | R      | 0     | Never seen set.                                              |
| 0x02 | 1    | OVERHEAT  | R      | 0     | **Heater Overheat (probable).** Seen set once, as mode `03` (with PRIME) on 2026-12-12 from the 14:13 power-up until the next power cycle: the panel showed "Heater Overheat, press RETURN to exit" (RETURN did nothing), the circulation pump never started, the heater ran at full power for 8 s and tripped off, and keys from HA changed nothing. Cleared by a power cycle (2026-12-13 09:34; the next priming ended normally). Probable, not confirmed: it is the only `$G0` bit that differed in that state. The firmware's "Heater Overheat" binary sensor is `v & 0x02`.<br />**Heater Overheat (probable)** (seen 2026-12-12 16:30:32 and 16:30:38, in a spa that was not heating, ignoring keys, and showing "Heater Overheat" on the panel). The firmware tests the bits (`v & 0x01` for priming, `(v & 0x50) == 0x50` for Serenity, `v & 0x02` for Heater Overheat), not the whole byte, so extra bits do not hide them. |
| 0x01 | 0    | PRIME     | R      | 1     | Priming. Set for about 4 min after power-up, or until RETURN is pressed on the panel. |

Values seen: `00` = normal, `01` = priming, `50` = Serenity, `03` = priming plus bit 1, 

##### `F2: (pumps)`

| Mask | Bit  | Name      | Access | Reset | Description                                                  |
| ---- | ---- | --------- | ------ | ----- | ------------------------------------------------------------ |
| 0xF8 | 7‑3  | Unknown   | R      | 0     | Never seen set.                                              |
| 0x04 | 2    | PUMP2     | R      | 0     | Pump 2 running, on tubs with a real second pump (reported by another owner, 2026-12-18; not seen on this tub). Pump 2 on this tub shows in `<heat>` bit 0. Set `pump2_status_field: "2"` and `pump2_status_bitmask: "0x04"` to use it. |
| 0x02 | 1    | JET1_HIGH | R      | 0     | Jet 1 running at high speed (jets).                          |
| 0x01 | 0    | JET1_LOW  | R      | 0     | Jet 1 running at low speed (Recirculation Active). The spa controls this by itself. |

##### `F3: (accessories)`

| Mask | Bit  | Name    | Access | Reset | Description                                                  |
| ---- | ---- | ------- | ------ | ----- | ------------------------------------------------------------ |
| 0x80 | 7    | LIGHT   | R      | 0     | Light on                                                     |
| 0x40 | 6    | OZONE   | R      | 1     | Ozone generator running. The spa runs it on its own schedule; read only (reported as the Ozone sensor) |
| 0x3F | 5‑0  | Unknown | R      | 0     | Never seen set.                                              |

##### `F4: (heat)`

| Mask | Bit  | Name     | Access | Reset | Description                                                  |
| ---- | ---- | -------- | ------ | ----- | ------------------------------------------------------------ |
| 0x80 | 7    | HEAT_LOW | R      | 0     | Heater on at low power (110V, one element active, one bar on the panel) |
| 0x40 | 6    | AT_TEMP  | R      | 0     | Water is at or above the setpoint.                           |
| 0x20 | 5    | Unknown  | R      | 0     | Never seen set.                                              |
| 0x10 | 4    | Unknown  | R      | 1     | Always set so far.                                           |
| 0x0E | 3‑1  | Unknown  | R      | 0     | Never seen set.                                              |
| 0x01 | 0    | OPTION   | R      | 0     | Option output on (on some spas this is actually pump 2)      |

Common values: `10` = idle, `90` = heater on (start-up, 110 V), `50` = at temperature, `11` = Jet 2 on.

##### **`F5: (temp)`**

Current temperature. One byte, hex, in the current units.

For **Fahrenheit**: In °F it stores whole degrees directly. 102°F = 66 (hex), 95°F = 5F (hex) 

For **Celsius**: The register holds one whole number (0-255). In °C the panel works in half degrees (Ex: 38.5, 39.0, 39.5), which a whole number can't hold, so the spa stores °C *doubled*. Ex: 39.0°C is stored as 39.0 x 2 = 78, which is `4E` in hex, 38.5°C is stored as 38.5 x 2 = 77, which is `4D` in hex.

##### `F6: (filter & heat)`

Bits 0-5 say what is cycle is running; bits 6 and 7 belong to the heater.

| Mask | Bit  | Name            | Status    | Description                                                  |
| ---- | ---- | --------------- | --------- | ------------------------------------------------------------ |
| 0x80 | 7    | HEAT_HIGH       | Confirmed | Heater on at full power (220 V, both elements active, three bars on the panel).<br />  (Why is this in the "filter" field?) |
| 0x40 | 6    | Unknown         | Seen      | On for up to about 40 s while the heater steps up from start-up to full power. Meaning unknown. ***THIS SHOULD BE LOOKED AT FURTHER AND MAY INDICATE HEATER ON LOW POWER, PERHAPS IN CONJUNCTION WITH F4 BIT7*** |
| 0x20 | 5    | FC4             | Confirmed | Filter cycle 4 running.                                      |
| 0x10 | 4    | FC3             | Confirmed | Filter cycle 3 running.                                      |
| 0x08 | 3    | Energy Interval | Seen      | Energy Interval is active. The spa's short temperature check with Jet 1 low |
| 0x04 | 2    | Unknown         | Unknown   | Never seen set.                                              |
| 0x02 | 1    | FC2             | Confirmed | Filter cycle 2 running.                                      |
| 0x01 | 0    | FC1             | Confirmed | Filter cycle 1 running.                                      |

Examples: `00` = nothing running, `08` = Energy Interval run, `01` = filter cycle 1, `A0` = filter cycle 4 with the heater at full power.

#### Notes

**Heater.** The heater has two stages, never on together: start-up (110 V) is F4, bit7, and full power is F6, bit7 . After about 4.5 min of heating the first clears and the second comes on. Both clear when heating stops.

**Unknown bits:** every bit marked "Never seen set" in the `$G0` tables above is a documented unknown. If one is set, the firmware turns on the "Unknown Status Bits" binary sensor for at least 60 s and logs `Unknown status bits SET: field 5 = 0x14, field 4 = 0x02` (every F number that holds an undocumented bit, with its byte) at WARN whenever the set changes, and an INFO line when they clear. 

#### `$G2` Get Clock

Read the spa's date and time.
Send: `$G2,0`
Expected Reply: `$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>`

* All fields are decimal.
* `<dow>`: Mon = `00` through Sun = `06`. **`09` = clock not set.**

#### `$G3` Unknown
Purpose unknown
Send: `$G3,0`
Expected Reply: `$G3,0,<nn>`

* `<nn>` has always been `00` so far.

#### `$G5` Get Temperature Units
Read the spa's temperature units.
Send: `$G5,0`
Expected Reply: `$G5,0,<nn>`

* `00` = °F, `01` = °C

#### `$G7` Get Setpoint
Read the target temperature.
Send: `$G7,0`
Expected Reply: `$G7,0,<nn>`

* Hex, in the current units (see `$G5`).
* °F: whole degrees, so `66` = 102 °F.
* °C: degrees × 2, so `4E` = 39.0 °C.

#### `$G8` Get Heat Mode
Read the heat mode.
Send: `$G8,0`
Expected Reply: `$G8,0,<nn>`

* `00` = Normal, `01` = Economy, `02` = Vacation

**Not used by the ESP32 (2026-12-28):** the heat mode, filter cycles and other settings come from the `$A4` register reads (and `$A7` announcements).  The firmware never sends `$G8` or `$G9` itself (the fallback was removed 2026-12-29: `$A4` has been reliable).

#### `$G9` Get Filter Cycles
Read the filter schedules, two cycles per request.

**Not used by the ESP32 (2026-12-28):** the heat mode, filter cycles and other settings come from the `$A4` register reads (and `$A7` announcements).  The firmware never sends `$G8` or `$G9` itself (the fallback was removed 2026-12-29: `$A4` has been reliable).

Cycles 1 and 2
Send: `$G9,0,<group>`
Reply: `$G9,0,F1,<hh>,<mm>,<dh>,<dm>,<days>,F2,<hh>,<mm>,<dh>,<dm>,<days>`

Cycles 3 and 4
Send: `$G9,0,<group>`
Expected Reply: `$G9,0,F3,...,F4,...` (same layout)

* `<hh>,<mm>` = start time, BCD
* `<dh>,<dm>` = duration in hours and minutes, BCD
* `<days>` = bitmask; add the values for multiple days. Bit 7 is not used.

| Sun    | Mon    | Tue    | Wed    | Thu    | Fri    | Sat    |
| ------ | ------ | ------ | ------ | ------ | ------ | ------ |
| `0x01` | `0x02` | `0x04` | `0x08` | `0x10` | `0x20` | `0x40` |

* Ex: Mon/Wed/Fri = `0x02 + 0x08 + 0x20` = `0x2A`. Every day = `0x7F`.

#### `$A4` Get Registers
Read an arbitrary  block of 10 memory registers.
Send: `$A4,0,<len>,<start>`
Expected Reply: `$A4,0,<r0><r1>...<r9>`

* `<len>` = number of registers returned. Ex: `0A` = 10
* `<start>` = address of the first register. Ex: `5A`
* `<r1>` to `<r9>` = Each register is 2 hex digits, with no separators. Ex: `01000000657F08000200`
* See the *Register Map* for meanings.

### 3.4 SET Commands

**These commands were copied from what was observed coming from the WiFi module on JP18. Which means the controller thinks they are coming from the WiFi app.** They work during priming and with WiFi module present or not present. Every write is answered within about 60-300 ms, usually by an `$A7` announcement of the register(s) that changed (3.1), which doubles as the confirmation. If no reply comes, the command was not taken; resend once.

**Always read after a write.** Every write frame the ESP32 sends (setpoint `$S3`, units `$S1`, heat mode `$S4`, filter cycle `$S5`/`$T9`, clock `$S6`, Serenity/timeouts `$T7`/`$T3`, register writes `$A9`, keys `$A0`) is followed by a read of what it changed: a `$A4` read of the register block (setpoint, units: also `$G7`; clock: `$G2`; keys: `$G0`). Register writes are compared with what was written: the log shows `Change confirmed: Setpoint = 100 F (register 0x5E)` at INFO, or `Change NOT confirmed: <setting> expected ..., spa has ...` at WARN (also if no read-back arrived within 15 s). `$T9` is read back but not compared (day-mask format not settled). Reads only count if they were sent after the write. This does not rely on the `$A7` announcement.

#### `$A0` Spa Controls

Simulates key presses on top panel

**Send**: `$A0,0,<control>`	(hex)
**Expected reply**: a `$G0` status frame with the changed bit. No `$A7`, since controls aren't settings.

| Control | Does on this tub | Change in the `$G0` reply | Confidence |
|---|---|---|---|
| `00` | Jet 1: steps off -> low -> high -> off | `<pumps>`: 00 -> 01 -> 02 -> 00 | Confirmed (ESP32), 123-176 ms |
| `01` | Sent by the app's "Jet 2" button; nothing happened on this tub. On a tub with a real second pump it toggles pump 2 (set `pump2_panel_button: "0x01"`) | none here; `<pumps>` bit 2 there | Seen (app capture, 2026-12); other tub reported by another owner, 2026-12-18, not tested by us |
| `07` | Light toggle | `<acc>` bit 0x80 | Confirmed (ESP32), 117-222 ms |
| `08` | Option: Jet 2 toggle | `<heat>` bit 0x01 | Confirmed (app) |
| `02`-`06` | seen on the panel bus, unidentified | | Unknown |

Examples:
- Light on (from off): `$A0,0,07,!,AA,55` -> `$G0,0,00,00,80,10,66,00` (light bit set).
- Jet 1 off to high: `$A0,0,00` twice, about 0.7 s apart -> `$G0` with `<pumps>` = `01`, then `02`.

All controls are toggles. The firmware reads the current state first and only sends when a change is needed.

#### `$S3` Set Temp

**Send:** `$S3,0,<nn>`	(hex)
**Expected reply:** `$A7,0,01,5E,<nn>` (register 0x5E = setpoint, echoing the new value), then `$H6,0,00` from the panel about 120-200 ms later.

**Note: °C is × 2:** the setpoint register holds one whole number (0-255). In °C the panel works in half degrees (38.5, 39.0, 39.5), which a whole number can't hold, so the spa stores °C × 2: 39.0 °C is stored as 78 (`4E`), 38.5 °C as 77 (`4D`). In °F it stores whole degrees directly. The water temperature in `$G0` uses the same rule.

| Want | Send | Reply |
|---|---|---|
| 102 °F | `$S3,0,66,!,AA,55` | `$A7,0,01,5E,66`, then `$H6,0,00` |
| 95 °F | `$S3,0,5F,!,AA,55` | `$A7,0,01,5E,5F` (Confirmed (ESP32), 184 ms) |
| 39.0 °C (°C mode) | `$S3,0,4E,!,AA,55` | `$A7,0,01,5E,4E` (Inferred) |

Read back with `$G7,0` -> `$G7,0,<nn>`. The panel limits Up/Down to 104 °F; whether the controller accepts more over the bus is untested. The firmware allows 60-104 °F (about 16-40 °C).

#### `$S6` Set Date/Time

Send**:** `$S6,1,D,<yy>,<mm>,<dd>,W,<dow>,T,<hh>,<mm>,<ss>`

**Fields:** `D` (literal); `<yy>`=year; `<mm>`=month; `<dd>`=day; `W` (literal); `<dow>`=Day of week; `T` (literal); `<hh>`=hour; `<mm>`=month; `<ss>`=second.

Decimal. dow Monday = 0. Sets date and time together.

**Expected reply:** `$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>` with the new date and time, 170-300 ms later. No `$A7` (the clock isn't a register).

Example, Wed 2 Dec 2026 9:15:00 PM:
```
$S6,1,D,26,12,02,W,2,T,21,15,00,!,AA,55
-> $G2,0,26,12,02,02,21,15,00
```
The WiFi app has also set the clock once in our captures (`neo3.pcap`, 2026-11-12 08:40 MT, about 22 min after power-up): `$S6,1,D,26,08,05,W,6,T,15,25,00`. The owner picked those values by hand in the app (not a phone sync), so the weekday does not match the date, and the controller accepted it anyway (it does not check the weekday against the date).

Second example, Fri 1 Jan 2027 7:05:00 AM: `$S6,1,D,27,01,01,W,4,T,07,05,00,!,AA,55` -> `$G2,0,27,01,01,04,07,05,00`.

Confirmed (ESP32), including during priming. With the **Sync Spa Clock** switch on, the firmware compares the reply to each of its own `$G2,0` clock polls with HA's time and sends `$S6` only when the clock reads "not set" (dow 09), is `clock_drift_s` (60 s) or more out, or is on another day. The first poll goes out `clock_first_poll_s` (90 s) after the ESP32 starts, or `clock_priming_poll_s` (30 s) after the spa starts priming while the ESP32 stays up (the spa is busy starting up and ignored a set sent 2.5 s before its own start-up dump on 2026-12-27); later polls are `clock_poll_s` (5 min) after the last one. After a set it polls again `clock_verify_s` (12 s) later and sets again if the clock is still wrong (3 tries). The spa's own `$G2` (boot announcement, echo of a set) is not acted on. With the switch off, or in Learning Mode, it never writes the clock.

#### `$S4` Set Heat Mode

**Fields:** the type is `<type>` = `$S4`; F0 = `0`; F1 = `<nn>`.

`<nn>`: `00` = Normal, `01` = Economy, `02` = Vacation.

**Expected reply:** `$A7,0,01,5D,<nn>` (register 0x5D = heat mode, echoing the new mode).

| Mode | Send | Reply |
|---|---|---|
| Normal | `$S4,0,00,!,AA,55` | `$A7,0,01,5D,00` |
| Economy | `$S4,0,01,!,AA,55` | `$A7,0,01,5D,01` (Confirmed (ESP32)) |
| Vacation | `$S4,0,02,!,AA,55` | `$A7,0,01,5D,02` (Confirmed (app)) |

Read back with `$G8,0` -> `$G8,0,<nn>`.

#### `$S1` Set Units

**Fields:** the type is `<type>` = `$S1`; F0 = `0`; F1 = `<nn>`.

`<nn>`: `00` = °F, `01` = °C.

**Expected reply:** `$A7,0,01,73,<nn>` (register 0x73 = units). The controller converts the setpoint but does not announce it, so read it with `$G7,0` (the ESP32 does this automatically). Readback `$G5,0` -> `$G5,0,<nn>`.

Example (app, 2026-12-03, confirmed): `$S1,0,01,!,AA,55` -> `$A7,0,01,73,01` in 0.26 s; `$G7` then read `4E` (39.0 °C, from 102 °F), water `4C` (38.0 °C), `$G5` read `01`. `$S1,0,00` -> `$A7,0,01,73,00`, `$G7` read `66` (102 °F) again. Unlike a raw `$A9` write to 0x73, `$S1` converts the setpoint.

#### `$S8` Set Clock Mode

**Fields:** the type is `<type>` = `$S8`; F0 = `1`; F1 = `<nn>`.

`<nn>`: `00` = 12 h, `01` = 24 h.

**Expected reply:** `$A7,0,01,5C,<nn>` (register 0x5C = clock mode).

Example: `$S8,1,01,!,AA,55` -> `$A7,0,01,5C,01` (24 h). Confirmed (app).

#### `$S5` Set Filter Cycle 

Send: `$S5,1,F<n>,T,<hh>,<mm>,D,<dh>,<dm>`

**Fields:** the type is `<type>` = `$S5`; F0 = `1`; F1 = `F<n>` (the letter F and the cycle number); F2 = `T` (literal); F3 = `<hh>`; F4 = `<mm>`; F5 = `D` (literal); F6 = `<dh>`; F7 = `<dm>`.

`<n>` = cycle 1-4. Start time, then duration, BCD-style.

**Expected reply:** `$A7,0,04,<reg>,<hh><mm><dh><dm>`: four registers starting at the cycle's start-hour register (cycle 1 = 0x60, 2 = 0x65, 3 = 0x6A, 4 = 0x6F). The day mask isn't touched; see Set Filter Days.

Example, filter cycle 2 at 6:45 PM for 1 h 30:
```
$S5,1,F2,T,18,45,D,01,30,!,AA,55
-> $A7,0,04,65,18450130
```
Second example, filter cycle 3 at 2:15 AM for 45 min: `$S5,1,F3,T,02,15,D,00,45,!,AA,55` -> `$A7,0,04,6A,02150045`.

Confirmed (app); times confirmed (ESP32) on 2026-12-02. One attempt got no reply; resend if no `$A7` comes back.

#### `$T9` Set Filter Days

#### Send: `$T9,1,<n-1>,<days>`

**Fields:** the type is `<type>` = `$T9`; F0 = `1`; F1 = `<n-1>`; F2 = `<days>`.

The app sends it right after Set Filter Cycle. `<n-1>` = cycle 0-3, `<days>` = day mask (3.4).

**Expected reply:** `$A7,0,01,<mask reg>,<days>` (cycle 1 = 0x5F, 2 = 0x64, 3 = 0x69, 4 = 0x6E).

Example, filter cycle 2 every day: `$T9,1,01,7F,!,AA,55` -> `$A7,0,01,64,7F`.

Confirmed (app, 2026-12-03): `$T9,1,00,01` -> `$A7,0,01,5F,01` (Sunday), `$T9,1,00,02` -> `$A7,0,01,5F,02` (Monday), `$T9,1,00,40` -> `$A7,0,01,5F,40` (Saturday), `$T9,1,00,2A` -> `$A7,0,01,5F,2A` (Mon/Wed/Fri), each 0.1-0.2 s after the `$T9`.

**The controller handles one write at a time.** The app sends `$S5` then `$T9` about 1.2-1.6 s later. When the `$S5` changed the time, the controller's `$A7` for it once took 1.5 s, and the `$T9` that arrived meanwhile was ignored (no `$A7`, `$G9` still showed `7F`). Wait for each write's `$A7` before sending the next. A `$S5` that changes nothing gets no `$A7`; `$S5,1,F1,T,00,00,D,00,00` (sent by the app after a restart) was ignored. Seen (app).

**Caution:** our `$T9` stored wrong masks on 2026-12-02 (the `$A7` echoed B2 and CB). We sent each `$T9` only 0.1-0.2 s after the `$S5`'s `$A7`, so it may be the same timing problem; untested with a longer gap. Until then, use Misc Settings instead: `$A9,1,01,<mask reg>,<days>`. Example, filter cycle 1 every day: `$A9,1,01,5F,7F,!,AA,55` -> `$A7,0,01,5F,7F`. Confirmed (ESP32).

#### `$A9`Misc Settings

Send: `$A9,1,<count>,<start reg>,<data>`

**Fields:** the type is `<type>` = `$A9`; F0 = `1`; F1 = `<count>`; F2 = `<start reg>`; F3 = `<data>` (`<count>` register bytes).

The general settings write. Hex for plain values, BCD for schedule bytes.

**Expected reply:** `$A7,0,<count>,<start reg>,<data>`, the same registers and values echoed back. An echo with different data means the controller rejected or altered the value.

| Example | Does | Expected reply | Confidence |
|---|---|---|---|
| `$A9,1,05,87,7F23150830` | No-heat time: every day, 23:15 for 8 h 30 | `$A7,0,05,87,7F23150830` | Confirmed (ESP32) |
| `$A9,1,05,54,7F23000900` | Silent time: every day, 23:00 for 9 h | `$A7,0,05,54,7F23000900` | Confirmed (app) |
| `$A9,1,01,64,7F` | Filter cycle 2 days = every day | `$A7,0,01,64,7F` | Confirmed (ESP32) |
| `$A9,1,01,59,1E` | Energy Interval (register 0x59) = 30 minutes | `$A7,0,01,59,1E` | Confirmed (ESP32) |
| `$A9,1,01,86,03` | Panel lock = Menu (`00` off, `01` panel, `02` temp, `03` menu; see 3.4) | `$A7,0,01,86,03` | Confirmed (ESP32, 2026-12-04) |
| `$A9,1,01,75,01` | Language = Spanish (`00`-`05`, see register 0x75); the panel switched at once | `$A7,0,01,75,01` | Confirmed (ESP32, 2026-12-04) |
| `$A9,1,01,73,01` | Units register = °C. **Doesn't convert the setpoint; don't use.** | `$A7,0,01,73,01` | Confirmed (ESP32) |
| `$A9,1,05,78,0000000013` | WiFi App Option Timer off (see below) | `$A7,0,05,78,0000000013` | Confirmed (ESP32) |

Schedule layout (5 bytes): `<days> <start hh> <start mm> <dur hh> <dur mm>`. `7F 23 15 08 30` = every day, 23:15, for 8 h 30.

**Units warning (2026-12-02):** `$A9,1,01,73,01` changed the units but **not** the stored setpoint. It stayed 100, which the spa then read as 50 °C (122 °F), and the heater came on. Changing units **on the panel** does convert (102 °F became 39 °C). Use Set Units (`$S1`) instead, then check the setpoint.

#### `$T3`, `$T6`, `$T7` Set Timeouts

**Fields:** the type is `<type>` = `$T3`: F0 = `1`; F1 = `<high>`; F2 = `<low>`; F3 = `<0x48>`; F4 = `<light>`. `$T6`: F0 = `1`; F1 = `<a>`; F2 = `<b>`. `$T7`: F0 = `1`; F1 = `<a>`; F2 = `<b>`.

**Expected reply:** an `$A7` announcement of the registers each one sets, as below.

**`$T3` confirmed (ESP32, 2026-12-03):** `$T3,1,0F,23,1E,2A,!,AA,55` -> `$A7,0,04,46,0F231E2A` in 0.3 s; the panel then showed pump high 15, pump low 35, light 42 min. Fields: `<high>`, `<low>`, `<0x48>`, `<light>`, minutes in hex. **Timeouts changed on the panel were not saved** (the menu reverted; nothing reached the registers), so set them with `$T3`. `$T6`, `$T7` not sent by us yet.

| App sent | Expected reply | Registers |
|---|---|---|
| `$T3,1,<ph>,<pl>,<x>,<lt>` e.g. `$T3,1,14,1E,28,25` | `$A7,0,04,46,<ph><pl><x><lt>` e.g. `$A7,0,04,46,141E2825` | 0x46-0x49 |
| `$T6,1,<a>,<b>` e.g. `$T6,1,05,02` | `$A7,0,02,51,<nn><a>` e.g. `$A7,0,02,51,3C05` | 0x51-0x52 |
| `$T7,1,<a>,<b>` e.g. `$T7,1,0A,02` | `$A7,0,01,53,<a>` e.g. `$A7,0,01,53,0A` | 0x53 |

The old notes map 0x46 = pump-high timeout, 0x47 = pump-low timeout, 0x49 = light timeout (minutes, hex); 0x48 unknown. So `$T3,1,14,1E,28,25` = pump high 20 min, pump low 30 min, 0x48 = 40, light 37. `$T6` changes unidentified registers (0x51-0x52); its second field (`02`) isn't stored. `$T7` is Serenity, below.

#### `$A9` WiFi App Option Timer (use unknown): 

Send: `$A9,1,05,78,<days><hh><mm><dh><dm>`

**Fields:** the type is `<type>` = `$A9` as in Misc Settings: F0 = `1`; F1 = `05`; F2 = `78`; F3 = the five bytes `<days><hh><mm><dh><dm>`.

The app's "Option timer" screen writes registers 0x78-0x7C with the usual schedule layout (day mask, start, duration, BCD). **We don't use it.**

**Expected reply:** `$A7,0,05,78,<data>` (the app's write was echoed after 2.9 s; ours after 0.3 s).

- App, 2026-12-03: `$A9,1,05,78,7F08570001` (8:57 AM for 1 min, every day) -> `$A7,0,05,78,7F08570001`. Confirmed (app). A second app save got no echo and wasn't stored.
- ESP32: `$A9,1,05,78,7F14160001` (2:16 PM for 1 min) -> echoed and stored, but **nothing changed in `$G0` at 2:16** (pumps, Option bit, heater). What it drives is unknown.
- Restored to the original `$A9,1,05,78,0000000013` (days `00` = off). Confirmed (ESP32).

#### `$T9` Serenity Mode 

Send:`$T7,1,<minutes>,02`

**Fields:** the type is `<type>` = `$T7`; F0 = `1`; F1 = `<minutes>` (hex); F2 = `02` (always).

Starts Serenity mode for `<minutes>` (hex, 5-240; the app offers no "off"), or changes the length while it runs. Serenity turns off recirculation (Jet 1 low), the heater and Jet 2 (Option); the light is not affected.

**Expected reply:** `$A7,0,01,53,<minutes>` (register 0x53 = Serenity minutes), then `$G0` with `<mode>` = `50` within about 0.4 s. The firmware's Serenity switch starts it for `serenity_minutes` (30) and turns it off with `$T7,1,01,02`.

Example, 20 minutes: `$T7,1,14,02,!,AA,55` -> `$A7,0,01,53,14`, then `$G0,0,50,00,...` with the heat byte 90 -> 10. Confirmed (app, 2026-12-03).

- It ends by itself: the 20-minute run started 14:25:44 ended 14:45:04 (19 min 20 s). Mode `00`, recirculation back 1 s later, heater on 36 s after that; the water reading dipped to 94 °F for ~30 s while stagnant water flushed through. Seen (2026-12-03).
- **Ending it from the bus (ESP32, 2026-12-04):** `$T7,1,01,02` (1 minute) ended a running Serenity within 5 s (`$G0` mode back to `00`). `$T7,1,00,02` was accepted (`$A7,0,01,53,00`) but did **not** end it, and a Light key press (`$A0,0,07`) only toggled the light. Confirmed.
- A panel button press ends it (mode back to `00`, recirculation back on within 1 s). Serenity started on the panel sends no command on JP18; only `$G0` shows it.
- The app shows stale values after a change; the controller took every one (announced 45, 20, 10, 80 min).

#### `$I0` WiFi App Reset (effect unknown): 

Send: `$I0,0`

**Fields:** the type is `<type>` = `$I0`; F0 = `0`; nothing else.

The app's "Reset" button sends `$I0,0,!,AA,55` (no data), repeated up to 3 times about 1-2 s apart.

**Expected reply:** none seen. No `$A7`, and `$G0` didn't change (2026-12-03, during Serenity). In the app, most status icons (pump, O3, F1, F2, broom) lit for about 10 s and then went out, so it may be an app-side display test or an alert reset. Seen (app). Not used by the ESP32.

## 4. Registers

The controller keeps its settings in a table of one-byte registers, addressed 0x00-0xFF. The panel, the WiFi module and the ESP32 each keep a copy, and the controller keeps them up to date. Settings live here; live state (pumps, light, heater, water temperature) does not, it is only in `$G0`.

### Summary

- **Size:** 256 addressable bytes, one byte per register. All 256 can be read. The read command's start address is one byte, so nothing past 0xFF can be asked for, but a read starting at 0xFA returns 10 bytes (0xFA-0x103) and the repeating pattern of 0xC8-0xFF carries on into them. The table may be larger than what the bus can reach.
- **Known:** about 60 registers have a known meaning. Many others read `FF` or `00` and are probably unused.
- **Not code:** the controller's program lives in its microcontroller's own flash, which the bus can't reach. This table is only the settings and status bytes the controller shares with the panel and the WiFi module, like a config file it hands out.
- **Non-volatile, mostly:** setpoint, schedules, heat mode, units, locks and timeouts survive a power cycle, so they are saved (EEPROM or flash). Some bytes change by themselves and are live values or counters: the counter at 0x43, the date at 0x96-0x98, and probably 0x06/0x07 and 0x1A-0x1D. From outside we can't tell which bytes are saved and which are only in RAM. The clock is not in the table and resets at every power cycle.

- **How it was found:**
  1. Captures of the WiFi module with a y-cable: the app polled `$A4,0,0A,<start>` and got 10 bytes back, and the controller announced every change as `$A7,0,<count>,<start>,<bytes>`. Changing one setting in the app or on the panel showed exactly which byte moved (setpoint 0x5E, heat mode 0x5D, schedules, and on 2026-12-04 the lock at 0x86).
  2. The boot dump: at every power-up the controller sends 0x00-0xB3 in seven `$A7` frames.
  3. ESP32 reads: any 10 bytes on demand, so two full snapshots can be compared (as for the 2026-12-04 lockup).

### How registers are read

| Way | Frame | Covers | Notes |
|---|---|---|---|
| Read request | `$A4,0,0A,<start>` -> `$A4,0,<10 bytes>` | any 10 registers from `<start>` | The reply carries no address, so match it to the request you just sent (the firmware remembers the last `<start>`). Reads 0x00-0xFF all work, 26 reads cover the whole table. Harmless: reading changes nothing. |
| Boot dump | `$A7,0,<count>,<start>,<data>` x 7 | 0x00-0x1D, 0x32-0x4F, 0x46-0x5E, 0x5F-0x77, 0x78-0x95, 0xA0-0xB3 | Sent once at every controller boot (3.5), and again when the panel asks for it at its own power-up. 0xB4-0xFF are never in the dump. |
| Announcement | `$A7,0,<count>,<start>,<data>` | the registers that just changed | After a write from us, the app or the panel (3.1). A schedule changed on the panel announces only its days register; the start and length, and any 0x00-0x1D change, show up only in the next read or boot dump. |
| Dedicated reads | `$G5`, `$G7`, `$G8`, `$G9` (3.2) | units, setpoint, heat mode, filter cycles | Same values as the registers, in the `$G` format. |

The firmware reads 0x3C-0x8B (8 reads) 15 s after it starts and every `settings_read_s` (600 s). Panel changes to filter cycles, Silent Time and No Heat Time (the spa announces only the days register, the start and length change silently) therefore show up in HA at the next full read; a separate re-read 20 s after a days announcement was removed on 2026-12-15 (schedules rarely change). It sends `$G0,0` and `$G7,0` every 60 s (`setpoint_poll_s`) and `$G0,0` every 5 s when no status arrived. It also takes every boot dump and announcement as it arrives.

### How registers are written

There is no "write any register" command that is safe for everything. Use the dedicated command where there is one:

| Register(s) | Write with | Notes |
|---|---|---|
| 0x46-0x49 timeouts | `$T3` | |
| 0x51-0x52 | `$T6` | meaning unknown |
| 0x53 Serenity minutes | `$T7` | also starts Serenity |
| 0x5C clock format | `$S8` | |
| 0x5D heat mode | `$S4` | |
| 0x5E setpoint | `$S3` | |
| 0x5F-0x72 filter cycles | `$S5` (times), `$A9` (day masks) | `$T9` stored wrong masks once; see 3.3 |
| 0x73 units | `$S1` | **not** `$A9`: a raw write doesn't convert the setpoint |
| 0x54-0x58 silent time, 0x87-0x8B no-heat time, 0x59 Energy Interval, 0x74 rotate view, 0x75 language, 0x86 panel lock, 0x78-0x7C | `$A9,1,<count>,<start>,<data>` | The general write. The controller echoes the stored bytes with `$A7`; different bytes mean it changed or refused the value. |

Rules learned the hard way:
- **Write only registers you understand.** The app's no-heat screen wrote 0xEA-0xEE instead of 0x87 and the panel then misbehaved until the bytes were restored and the spa power-cycled (see 0xEA below).
- **One write at a time.** Wait for the `$A7` echo before the next write (the firmware waits `cmd_gap_ms` after every command).
- The firmware writes only the registers in the table above; it has never written 0x00-0x45, 0x80-0x85, 0x8C-0xE9 or 0xEF-0xFF.

### Which registers change

Registers that change in normal use: 0x43 (a counter), 0x46-0x49, 0x51-0x58, 0x5C-0x75 (settings, schedules, setpoint), 0x78-0x7C, 0x86 (lock), 0x87-0x8B, 0x95 and 0x96-0x98 (date). Everything else has been constant in every read so far, apart from 0x06, 0x07, 0x09 and 0x1A-0x1D during the 2026-12-04 lockup. The 2026-12-12 overheat state set the same 0x06/0x07/0x09/0x1A-0x1D signature as the 2026-12-04 lockup (read 2026-12-12 14:43 and 2026-12-13 06:00, back to normal at 2026-12-13 10:41 after a power cycle); see [incident-2026-12-12-register-alert.md](incident-2026-12-12-register-alert.md). A change in any of those "constant" registers is worth a closer look; a local daily check compares all 256 against a baseline for exactly that.

### Register Map

| Reg | Meaning | Now | Confidence |
|---|---|---|---|
| 0x00 | unknown | `02` | Unknown |
| 0x01-0x05 | unknown | `00` | Unknown |
| 0x06 | **unknown, but indicative of Heater Overheat** (also `01` in the 2026-12-04 lockup) | `00`; `01` in the overheat state | Speculation |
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
| **0x43** | **A counter in increments of 6, exact meaning unknown. Possibly a boot counter.** | **`5A`** | **Seen** |
| 0x44-0x45 | constant `AA 55` (same bytes as the frame trailer) | `AA 55` | Seen |
| **0x46** | **pump-high timeout, min** | **`0F` = 15** | **Confirmed** |
| **0x47** | **pump-low timeout, min** | **`23` = 35** | **Confirmed** |
| 0x48 | unknown (set by `$T3`) | `1E` | Unknown |
| **0x49** | **light timeout, min** | **`2A` = 42** | **Confirmed** |
| 0x4A-0x50 | unknown | `00 00 07 00 00 03 00` | Unknown |
| 0x51-0x52 | unknown (set by `$T6`) | `3C 05` | Unknown |
| **0x53** | **Serenity minutes (set by `$T7`)** | **`01`** | **Confirmed** |
| **0x54-0x58** | **Silent time<br />days (bitmask).  bit0=Sun --> bit6=Sat.  Ex: every day = 7F.  mon-fri=3E,<br />start hour, start min, duration hour, duration min (all BCD)**** | **`7F 23 00 09 00` = every day 23:00 for 9 h** | **Confirmed** |
| **0x59** | **Energy Interval, minutes (hex): how often the spa runs the pump to check the water temperature.** | **`1E` = 30 min** | **Confirmed (2026-12-15)** |
| 0x5A | unknown | `01` | Unknown |
| 0x5B | unknown | `00` | Unknown |
| **0x5C** | **clock format: `00` 12 h, `01` 24 h** | **`00`** | **Confirmed** |
| **0x5D** | **heat mode: `00` Normal, `01` Economy, `02` Vacation** | **`00`** | **Confirmed** |
| **0x5E** | **setpoint (°F, or °C x 2)** | **`56` = 86 °F** | **Confirmed** |
| **0x5F-0x63** | **Filter cycle 1<br />days (bitmask).  bit0=Sun --> bit6=Sat.  Ex: every day = 7F.  mon-fri=3E,<br />start hour, start min, duration hour, duration min (all BCD)** | **`2A 09 00 02 00`** | **Confirmed** |
| **0x64-0x68** | **filter cycle 2 (same as above)** | **`7F 12 00 02 00`** | **Confirmed** |
| **0x69-0x6D** | **filter cycle 3 (same as above)** | **`7F 15 00 00 00`** | **Confirmed** |
| **0x6E-0x72** | **filter cycle 4 (same as above)** | **`7F 18 00 00 00`** | **Confirmed** |
| **0x73** | **temp units: `00` °F, `01` °C** | **`00`** | **Confirmed** |
| **0x74** | **rotate view: `00` normal, `01` rotated; panel change announced** | **`00`** | **Confirmed (panel); writing it with `$A9` untested** |
| **0x75** | **language: `00` English, `01` Spanish, `02` French, `03` German, `04` Norwegian, `05` Italian ** | **`00`** | **Confirmed** |
| 0x76-0x77 | unknown | `00` | Unknown |
| 0x78-0x7C | WiFi App Option Timer: days, start, duration (what it drives is unknown) | `00 00 00 00 13` = off | Seen |
| 0x7D | unknown | `00` | Unknown |
| 0x7E | WiFi module answered at boot | `01` | Inferred (7 boots) |
| 0x7F | unknown | `00` | Unknown |
| 0x80-0x83 | unknown | `32 32 32 32` | Unknown |
| 0x84-0x85 | unknown | `00` | Unknown |
| 0x86 | **Panel locks** (see Panel locks below): `00` none, `01` panel lock, `02` temp lock, `03` menu lock ; each change announced at once, e.g. `$A7,0,01,86,02`). <br />**Writable:** `$A9,1,01,86,00` -> `$A7,0,01,86,00` in 0.28 s cleared a menu lock | `00` | Confirmed |
| **0x87-0x8B** | **No heat time<br />days (bitmask).  bit0=Sun --> bit6=Sat.  Ex: every day = 7F.  mon-fri=3E,<br />start hour, start min, duration hour, duration min (all BCD)** | **`14 12 00 00 00`** | **Confirmed** |
| 0x8C-0x94 | unknown | `00` | Unknown |
| 0x95 | unknown; announced as `00` around pairing and boot, and each time the panel menu is opened | `00` | Unknown |
| 0x96-0x98 | a date, dd mm yy: `30 11 26` on the WiFi pairing day, `04 12 26` today. Possibly the date of the last clock set or power-up | `04 12 26` | Inferred |
| 0x99-0x9F | unused? | `FF` | Unknown |
| 0xA0-0xB3 | unknown; 0xA0 maybe equipment config. Pairs of `00 01` from 0xA6 | `1E 01 50 01 32 01 00 01 ...` | Unknown |
| 0xB4-0xBD | unused? | `FF` | Unknown |
| 0xBE-0xC7 | unknown | `00` | Unknown |
| 0xC8-0xFF | a repeating 6-byte record `01 01 00 15 24 08` (0xCE reads `08`, the only break in the pattern) | | Unknown |
| 0xEA-0xEE | inside that record. The app's no-heat screen (3:01 AM for 1:03, Mon/Wed/Fri) wrote `D9 D9 D0 F5 F5` here (`$A7,0,05,EA,...`) instead of 0x87-0x8B. Afterwards the panel misbehaved (most buttons dead, Menu toggled the jets); we restored `24 08 01 01 00`, power-cycled, and the panel worked again. **Don't use the app's no-heat screen.** | `24 08 01 01 00` | Seen (app) |

#### Panel locks (register 0x86)

The locks are mutually exclusive: 0x86 holds one value, so only one lock can be on at a time. What each lock blocks on the panel:

| 0x86 | Lock | Blocks | Still works |
|---|---|---|---|
| `00` | Off | nothing | everything |
| `01` | Panel | jets and temperature | the menu (so it can be unlocked from the panel) |
| `02` | Temp | temperature up/down | jets, light, menu |
| `03` | Menu | the menu | jets, light, temperature |

- Set from the panel menu, the controller announces the new value at once (`$A7,0,01,86,<nn>`).
- Written from the bus with `$A9,1,01,86,<nn>`; echoed as `$A7,0,01,86,<nn>` in about 0.3 s. Confirmed (ESP32): writing `00` cleared a menu lock.
- **If menu lock is on, there are only two ways to undo it:** from the ESP32 (one write of `00`, the firmware's Panel Lock select), or by power-cycling the spa and opening the menu while it is priming, goign to panel lock menu and disabling. The panel's menu can't be used otherwise, since it is the thing that is locked.
- Locks only affect the panel. Bus commands from the ESP32 (keys, setpoint, settings) still work with any lock on.



## 5. Boot Process

How the controller starts, what each side sends and when. Times are approximate and measured from the controller's first frame ("t0") unless noted; the test records in 5.5 have the exact captures.

### 5.1 What the controller does at power-up

| When | Controller | Notes |
|---|---|---|
| Power-up | Clock resets to 00:00, day 09 ("not set"). Settings and schedules survive. | The controller is silent for a while before its first frame. Seen: about 3 s to about 55 s (not understood; it depends on the boot). |
| t0 | First `$G0`: priming (mode byte bit 0 set), ozone on. A second `$G0` follows about 1 s later. | From here until priming ends, the controller does **not** broadcast `$G0` on its own; every `$G0` is a reply to a poll. |
| t0 + about 2 s | `$F2,0`: "is a WiFi module there?" | See 5.2. It only appears at boot and is never relayed to the cloud. |
| t0 + about 5 to 7 s | `$G2` (clock, day 09 = not set), `$G1` (controller broadcast, purpose unknown), `$G0`. | `$G2` carries the time counting from power-up (for example 00:01:06). |
| t0 + about 6 to 10 s | Register dump: seven `$A7` frames over about 2 s, 200-350 ms apart (0x32, 0x00, 0x32 in 10-byte pieces, 0x46, 0x5F, 0x78, 0xA0). Register 0x43 (counter) is up by 6. | Covers registers 0x00-0x1D, 0x32-0x4F, 0x46-0x5E, 0x5F-0x77, 0x78-0x95 and 0xA0-0xB3. The first block starts at 0x32: this is the controller's "I just rebooted" mark. |
| t0 + about 4 to 5 min | Priming ends: mode byte bit 0 clears (about 3 min 45 s to 5 min; or earlier if RETURN is pressed). Ozone goes off. | Jet 1 low starts by itself at the end of priming. |
| After priming | `$G0` broadcasts resume (every 1-5 s while a pump runs). Heater low about 35 s after the pump starts; high about 4.5 min later. | The heater runs only while a pump circulates. |

Example (a boot with a WiFi module that answers):
```
$G0,0,01,00,40,10,64,00,!,AA,55     controller: status, priming
$F2,0,!,AA,55                       controller: WiFi module there?
$F2,0,6E,!,AA,55                    WiFi module: yes (repeated 5-9 times)
$G2,0,26,12,02,09,00,00,05,!,AA,55  controller: clock, not set (day 09)
$G1,0,02,C0,51,!,AA,55              controller broadcast, purpose unknown
$A7,0,1E,32,...                     controller: register dump, 7 frames
```

### 5.2 The WiFi module and the `$F2` probe

- **No WiFi module, or one that does not answer:** the controller sends 5 `$F2,0` probes, 10 s apart, then stops. Register 0x7E reads `00`. It still finishes its start-up (the dump comes about 5 s after the first probe in the December boots, about 45 s after the fifth in October and November).
- **WiFi module answering:** one probe, then `$F2,0,6E` about 0.2-0.3 s later, repeated 5 to 9 times, 0.5-1 s apart. Register 0x7E reads `01`. The start-up frames follow about 5 s after the probe.
- **A paired WiFi module with the app open** starts talking about 40 s after the dump: an `$A4` sweep (00, 0A, 14, 1E, then again from 00 through 28, 32, 3C, 46, 50, 5A; about 2 s apart), then `$G5`, `$G7`, `$G3`, `$G2` and `$G8` about every 30 s each.
- **The ESP32 does not answer `$F2`.** The controller accepts commands without a WiFi module (Boot A), so we don't need to imitate one.

### 5.3 What the ESP32 does

The ESP32 on JP18 is powered by the spa, so it normally reboots with the spa (an ESP32 powered from elsewhere does not). Times are seconds after the ESP32 starts (the first frame arrives about 3 s after that in the December 28 boots).

| When | ESP32 | Notes |
|---|---|---|
| +0 s | Starts and listens on the bus. | A log viewer connects 5-90 s later; the firmware stores its first 2 minutes of log and replays them (see Boot D). |
| Until 10 s after the 5th `$F2` probe | **Sends nothing** (quiet start-up), so the controller boots uninterrupted. Counts the controller's `$F2` probes. | Fewer probes (a WiFi module answered): 12 s after the last one. No probe ever (ESP32-only restart): 20 s after the ESP32 starts. Hard limit 120 s. |
| About +3 s | First frame heard ("Receiving frames from spa"), first Status update logged. | |
| End of quiet start-up | `$G0,0`, then the settings reads, `$G7,0` (setpoint) and so on follow as usual. | While **Wait until priming finishes** is on, `$G0` is the only frame sent until priming ends plus 10 s. |
| About +10 s | Hears the register dump: logs "Spa rebooted" and "Recd bootup register dump". | Needs the ESP32 to be up at that moment. |
| After the quiet start-up | Reads the settings: 8 `$A4` reads (0x3C-0x8B), then every 10 min. | Skipped in Listen Only Mode and Learning Mode, held by Wait. |
| 10 s after the reply to the first `$G0` (the set waits for `can_update_clock`, see 5.4) | First clock poll: `$G2,0`. The controller replies `$G2,0,<yy>,<mm>,<dd>,<dow>,<hh>,<mm>,<ss>`. If the reply shows the clock not set (day 09), 60 s or more off, or on the wrong day, the ESP32 sends the set-time command `$S6,1,D,<yy>,<mm>,<dd>,W,<dow>,T,<hh>,<mm>,<ss>` (example `$S6,1,D,26,12,28,W,0,T,17,02,01`; W is Monday = 0), and the controller answers with a `$G2` echo within about 0.2 s. | 12 s after a set, another `$G2,0` poll checks that it took (up to 3 tries). Then a poll every 5 min. Full command in 3.4, Set Date/Time. |
| A probe long after the last one | The spa rebooted while the ESP32 stayed up: the quiet start-up begins again. | A probe more than 30 s after the previous one. |

### 5.4 Do not set the date too early

The set-time command (`$S6`, 3.4 Set Date/Time) is a write, and the controller ignores some writes while it is still starting up. On 2026-12-27, a clock set sent about 58 s after power-up, 2.5 s before the controller's own start-up dump, was ignored: no `$G2` echo, and the clock kept counting from power-up. The same set sent after priming (and a set at +8 s in Boot A, with no WiFi module) was accepted at once, with an echo within 0.2 s. So early writes are not reliable either way.

Rules the firmware follows:
- Do not set the clock until the **Clock Set Delay** (an HA number, seconds, default 60, saved in flash) has passed since priming ended (observed 2026-12-29: every boot where the clock was set before the heater's first start upset the top panel; boots where it was set afterwards, or by switching Sync on later, did not). The firmware keeps a flag `can_update_clock`: false from an ESP32 boot and at every spa reboot, true once the Clock Set Delay has passed since priming ended (counted from the first status frame without priming after an ESP32-only restart). On 2026-12-29 a boot where the clock was set 18 s after the heater started still failed, so the delay is now a setting for testing. Clock polls (reads) still run while it is false.
- Never set the clock from the spa's own start-up announcement: only a reply to our own `$G2,0` poll counts.
- Quiet start-up: the ESP32 sends nothing at all until 10 s after the controller's 5th `$F2` probe, so the controller finishes its own boot uninterrupted. Then one `$G0,0`, then the clock poll 10 s after its reply.

Whether a clock set during priming contributes to the Heater Overheat seen after some reboots is not settled (5.5, Boot D).

### 5.5 Test records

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
| 13:24:24.976 | +5.2 | `$G1,0,02,C0,51` | controller broadcast, purpose unknown |
| 13:24:24.983 | +5.2 | `$G0,0,01,...` | status |
| 13:24:25.361-27.116 | +5.6 to +7.4 | `$A7` dump, 7 frames | 0x32, 0x00, 0x32 (10 regs), 0x46, 0x5F, 0x78, 0xA0; 200-350 ms apart. Boot counter 0x43 = F4 (was EE: +6). 0x7E = 01 |
| 13:24:27.313 | +7.6 | `$G0,0,01,...` | status |
| 13:24:45.595 | +25.8 | ESP32 `$S6` | clock sync 20 s after the dump (the design then; replaced 2026-12-28, see 6. Polling); `$G2` echo 10 ms later |
| 13:25:04.129 | +44.4 | `$A4,0,0A,00` | **first frame from the WiFi module/app after boot** (39 s after the dump) |
| 13:25:04-13:25:46 | | `$A4` sweep | 00, 0A, 14, 1E, then restarted at 00 and went on through 28, 32, 3C, 46, 50, 5A (14 reads, ~2 s apart, mixed with `$G5`/`$G7`/`$G3`). It stopped at 0x5A, not 0xB4 |
| from 13:25:35 | | `$G5`, `$G7`, `$G3`, `$G2`, `$G8` | repeating, each about every 30 s while the app stays open |

Also seen in boot C:
- With the app open, the controller sends `$G0` on its own every 1-5 s, but **not during priming**: from power-up until priming ended, every `$G0` was a reply to the ESP32's poll. The broadcasts resumed the moment priming ended.
- Priming (mode 01) ended at 13:28:01, 3 min 43 s after power-up; Jet 1 low started 0.8 s later and ozone went off at the same moment. Heating started at 13:28:36.
- Opening the app's General Info screen sent no new frames; the app kept its normal `$G5`/`$G7`/`$G3`/`$G2`/`$G8` cycle.
- All `$G3` and `$G5` replies were `00` (°F).

#### Boot D (2026-12-27 and 28): power-cycles with our ESP32 on JP18

The ESP32 is powered through JP18, so a spa power-cycle also reboots the ESP32. Times from the ESP32 log and Home Assistant history (America/Denver); "+s" is seconds after the spa powered up, taken from the spa's own clock, which counts from 00:00 at power-up and shows day 09 until set.

| | Boot at 8:02 PM | Boot at 10:33 PM | Boot at 10:45 PM |
|---|---|---|---|
| Sync Spa Clock | on | on | off |
| Wait until priming finishes | off | off (switched on 44 s earlier; the ESP32 reboot lost it, see below) | off |
| Clock set sent | at 8:02:33 (+58 s, during priming) and 8:07:09 | not seen (the ESP32's first ~30 s is not in the log); the spa clock read correct at 10:38 PM, so it was almost certainly set | no |
| Did the set take | the first no, the second yes | yes (inferred) | n/a (clock stayed at power-up time) |
| Pump after priming | none | none | Jet 1 low from the start of heating |
| Result | Heater Overheat 8:11:45 PM | Heater Overheat 10:42:09 PM | no overheat |

Timeline of the 8:02 PM boot, measured on the spa's clock: power-up +0 s (8:01:36); the ESP32 is up at about +28 s (8:02:04); the spa's first frame, a `$G2` "not set", at about +55 s; priming starts, the register dump runs and `$F2` is asked at +60 to +62 s; priming ends at +5 min (8:06:37); Heater low starts 35 s after priming ends; high starts 265 s later (8:11:37); the overheat latches 8 s after that (mode byte bit 1, 0x02, set: first `16`, then `03` with the priming bit also set; heater off, no pump). The 10:33 PM boot ran the same sequence (priming end 10:37:01, low 10:37:36, high 10:42:01, overheat 10:42:09). Recirculation Failure ("no pump for 60 s") fired about 1 min after priming ended in both.

What we know and what we guess:
- **Seen:** a clock set sent while the controller is still starting up is ignored. At 8:02 PM there was no `$G2` echo, and the clock read 00:02:00 "not set" a minute later, counting from power-up. A set after priming (8:07:09 PM, 8:14 AM) took at once with an echo within 0.2 s.
- **Seen:** the three boots above; overheat came only in the two where the heater reached high with no pump running. A set at 8:14 AM, while a filter cycle already had the pump on and the heater ran high, did nothing bad.
- **Guess:** whether the clock set is involved in the overheat at all. The only boot without a clock set was also the only one with the pump running; it is one boot. Repeat tests are pending.
- **Seen:** the ESP32 log capture misses the first 25-30 s after an ESP32 reboot (the `esphome logs` loop needs that long to reconnect). The firmware now keeps a boot record of its first 2 minutes (every INFO and WARN line it logged, plus routine reads, held frames and mode byte changes, each stamped with seconds since power-up) and prints it once when a log client connects. First connections after a reboot were seen at 5 to 90 s.
- **Seen:** the "Wait until priming finishes" switch, turned on 44 s before the 10:33 PM power-cycle, was back OFF afterwards (HA history). **Guess:** ESPHome writes a changed value to flash after a delay (about a minute by default), so a change made just before a power-cut is lost.

Still open:
- Paired WiFi module with its WiFi down.
- Why the startup timing differed between Nov and Dec with no WiFi module answering.
- Why the WiFi module's answer pattern varies: 9 answers ~0.53 s apart (4 boots), 5 ~1.02 s apart (2 boots), 7 on Dec 2.

---



### 5.6 Clock-set tests (2026-12-28 on)

Question: does setting the clock after a spa boot make the top panel come up wrong? Failure = most panel buttons send the Jet 1 key and the display shows Celsius. Registers (0x00-0x1D, 0xCA-0x108) read normal during a failure. Times are Mountain. "Delay" = the rule in force when the clock was set (5.4). One row per spa boot; add rows as tests are run.

| Date, boot | Wait | Sync | Delay rule | Priming ended | Heater Low | Clock set | Panel |
|---|---|---|---|---|---|---|---|
| Dec 28 21:33 | on | on | 10 s after the Wait release | 21:37:13 | 21:37:49 | 21:37:24 | **bad** |
| Dec 28 21:44 | off | off | none (not set at boot) | 21:44:59 | 21:45:35 | none; Sync switched on at 21:51:14 (heater High) | good |
| Dec 28 21:54 | on | on | 10 s after the Wait release | 21:54:37 | 21:55:13 | 21:55:28 | good |
| Dec 28 22:32 | on | on | heater started + 15 s | 22:32:41 | 22:33:07 | 22:33:25 | **bad** |
| Dec 29 07:15 | on | on | Clock Set Delay 120 s | 07:15:15 | not noted | 07:17:17 | not reported |
| Dec 29 07:25 | on | on | Clock Set Delay 300 s | 07:25:19 | 07:25:55 (High 07:30:21) | 07:30:21 | good |
| Dec 29 07:38 | on | on | Clock Set Delay 300 s | 07:38:42 | 07:39:18 (High 07:43:44) | 07:43:44 | fine after boot; **failed about 07:51** (7 min after the set, nothing in the ESP32 log at that time; one `$A4` read at 0x50 got no reply at 07:39:25; the ESP32's 10-min settings read ran at 07:49:24-26) |
| Dec 29 07:52 | on | on | Clock Set Delay 300 s | 07:52:58 | 07:53:34 | 07:58:00 | **failed** (time not noted yet); the ESP32's first register load had a corrupt frame (07:53:41) and one read with no reply (0x6E) |
| Dec 29 08:07 | on | on | Clock Set Delay 600 s | 08:07:58 | 08:08:26 | 08:17:53 | **failed** at 08:16:50 (Tim, confirmed), 1 min before the set; panel clock still wrong; register load 8 of 8, no corrupt frame |
| Dec 29 08:23 | on | on, Simulate WiFi Module on | Delay 300 s | 08:23:41 | 08:24:17 | none yet | **failed** about 1.5 min after power-up (Jet 1 cycling from 08:25:19); controller sent only 1 probe (answered), then stopped probing |
| Dec 29 08:28 | on | off, then on at 08:40 | Delay 30 s | - | 08:29:28 | 08:40:23 | good (checked 08:59); Register Load On |
| Dec 29 09:11 | on | on, Simulate on, first clock poll held until the delay | Delay 300 s | 09:11:55 | - | 09:16:58 | **failed** at 09:16:11, before any clock frame |
| Dec 29 09:24 | on | off, Simulate off, Register Load On | - | - | - | none | **failed** about 9:25; the ESP32's first register load ran 09:25:14 to 09:25:16 |
| Dec 29 09:37 | on | off, Simulate off, Register Load Off (no register load ran until 10:00) | Delay 300 s | - | 09:52:25 | none | good, panel fine for an hour untouched (Tim 10:38) |
| Dec 29 10:42 | on | off, Simulate off, Register Load Off | Delay 300 s | 10:46:26 | - | none | good (Tim 10:53) |
| Dec 29 10:54 | on (spa-only reboot, ESP32 kept running) | off, Simulate off, Register Load Off (no load ran) | Delay 300 s | ~10:54 | - | none | good (Tim 12:00) |
| Dec 29 12:04 | on | off, Simulate off, Register Load Off | Delay 300 s | 12:04:36 | - | none | good (Tim 12:14) |
| Dec 29 13:27 | on | off, Simulate off, Register Load Off | Delay 300 s | - | - | none | good (Tim 13:53). Boots at 12:51, 12:58 (two) and 13:19 were not proper tests and are left out |

Reading so far: the order "after the heater started" did not prevent a failure (22:32). Two boots with the same 300 s delay gave opposite results (07:25 good, 07:38 bad) although the set landed 0.6 s after heater High in both, so the set's timing does not explain the difference. The 07:38 boot was fine for 12 min after power-up and for 7 min after the set, then failed with no change in any `$G0` field, so a failure is not tied to the set itself. Dec 29 08:07: the panel failed before the clock set (about 9 min after power-up, set came at 10 min), so the set is not the cause, and this boot had a clean register load, so a lost read is not needed either. Both failures with a known time came 9 to 12 min after the spa powered up. Open: what happens at about +10 min (the ESP32's first 10-minute settings read comes 2 min earlier), whether boots with Sync off or in Listen Only ever fail, and exactly when each failure starts.

## 6. Polling

| Command | Send | Why |
| ------- | ---- | --- |
| `$G0,0` | After 5 s without a status frame; once every 60 s whatever else arrived; after every command | The spa is often silent, while in Silent Mode, and in between Energy Intervals. Gets status, temperature and the other sensors and avoids stale HA entities. While **Wait until priming finishes** holds the ESP32 back, `$G0` is the only frame sent |
| `$G7,0` | Every 60 s | Setpoint |
| `$G2,0` | First poll `clock_after_g0_s` (10 s) after the spa's reply to the first status poll (see 5.3 quiet start-up). After that 5 min after the last poll (`clock_poll_s`). Also 12 s after any clock set (`clock_verify_s`), and 2 s after Sync Spa Clock is switched on | Clock check. The clock is set (`$S6`) only if the reply to one of these polls shows the spa clock not set (day 09), 60 s or more out (`clock_drift_s`), or on the wrong day. A `$G2` the spa sends on its own (boot announcement, echo of a set) is never acted on. If a set did not take, the 12 s poll sets it again (3 tries, then it tries again after 2 min). With Wait on, the poll is held until priming ends plus `prime_wait_s` |
| `$A4` reads, 0x3C-0x8B (8 reads) | 15 s after start-up and every 10 min | Settings (see 6.5) |


### Where each piece of data comes from (summary, 2026-12-30)

Many items are on more than one list.

**1. Announcements (the controller sends them unasked)**

| Frame | Gives | When |
|---|---|---|
| `$G0` | Status: priming, Serenity, overheat, Jet 1 off/low/high, Jet 2, light, ozone, heater (low/high), at target, water temperature, filter cycle running | Every 1-5 s while a pump runs; right after any change or command |
| `$G2` | Spa clock (date, time, day of week; day 09 = not set) | Once at boot, right after a clock set |
| `$G1` | Controller broadcast, purpose unknown | At boot |
| `$A7` | The new value of any register that changed: setpoint, heat mode, units, timeouts, Serenity minutes, Silent Time days, 12/24 h, rotate view, language, panel locks, filter and No Heat Time **days**, register 0x95 (menu opened), WiFi module present (0x7E) | When a setting changes, from the panel, the app or us |
| `$H6` | Setpoint acknowledged | After a setpoint change |
| `$F2,0` | "WiFi module there?" | At boot, 5 times 10 s apart |

**2. The boot dump (`$A7`, seven frames, once per spa boot)**

Registers 0x00-0xB3 with gaps (seen in the log as 0x00-0x1D, 0x32-0x3B, 0xA0-0xB3 blocks plus per-register announcements for 0x46 on). That covers almost every setting: the timeouts (0x46-0x49), Serenity minutes, Silent Time, Energy Interval, clock format, heat mode, setpoint, filter cycles 1-4, units, rotate view, language, panel lock, No Heat Time, the date at 0x96-0x98 and the unknown blocks. It does not carry the live state (that is `$G0`) or the water temperature.

**3. `$G0` status (the only source of live state)**

Priming, Serenity, overheat, Jet 1 state, Jet 2, light, ozone, heater low/high, at target, water temperature, filter cycle running. Registers hold settings, not live state.

**4. Specific queries**

| Query | Gives |
|---|---|
| `$G0,0` | The same status as above, on demand (also the only way to get it during priming) |
| `$G2,0` | Spa clock |
| `$G3,0` | Unknown (always `00`) |
| `$G5,0` | Temperature units |
| `$G7,0` | Setpoint |
| `$G8,0` | Heat mode (not used by the ESP32) |
| `$G9,0,<group>` | Filter cycles, two per request (not used by the ESP32) |

**5. Register read (`$A4,0,0A,<start>`, 10 registers per read)**

Any register 0x00-0xFF. The ESP32 reads 0x3C-0x8B (8 reads) at start-up and every 10 min, which gives settings, filter and Silent/No Heat schedules, locks, the WiFi option timer and register 0x7E. Only a read shows, for instance, a filter-cycle **time or length** or a Silent Time change made at the panel (the spa announces only the days register). Not in any other list: unknown blocks outside the boot dump, such as 0xB4-0xFF, and the counter at 0x43 between boots.

## 7. Still unknown

- `$G0` F0, F4 bit 0x10, F6 bits 6 and 2; how Serenity's 0x50 splits. (The two heating bits are the heater's two stages, 2.4.)
- Registers 0x00-0x45 (0x06/0x07 and 0x1A-0x1D changed during the 2026-12-04 lockup; the lock itself is 0x86).
- Why `$G0` came in 25-30 min waves with no WiFi module (probably pump-on periods, see "When status frames are sent").
- `$G1` fields, `$G3`, `$H3`, `$I0` (app Reset, effect unknown), `$F1`. 
- Registers 0x48, 0x51-0x52, 0x78-0x7C, 0x95, 0x96-0x98, 0xA0-0xB3.
- What caused the 2026-12-04 panel lockup.
- An ozone command (none in any capture; the spa runs ozone on its own schedule, so the firmware only reports it). Serenity: found, `$T7` (3.3).
- One unexplained ~6-hour overnight bus silence (2026-10). Possibly a long gap between `$G0` waves.

## 8. Hardware history

| Date | Setup | Result |
|---|---|---|
| Sep-Nov | ESP32 with auto-direction RS-485 (receive only), then the U094 on the RJ-45 pairs and JP18 | Receive worked; transmit never accepted (one GREEN-pair success, see neo-top-panel.md) |
| Nov 30 | U094 on JP18; tried parity, preamble, terminator, timing and the `$F2` answer | Nothing helped; our frames were byte-identical to the WiFi module's |
| Nov 30 | Measured idle A-B: 0.06 V with the WiFi module plugged in, 3.87 V without | Auto-direction boards only drive "0"s; "1"s rely on 4.7 k bias, which the WiFi module's load swamps |
| Dec 2 | MAX3485 with EN driven by the ESP32 (plus the TX/RX label swap) | **Every command works** |
| Dec 3 | WiFi module unplugged (boot A) | Commands still work |

## 9. Project Notes

### 6.1 Design decisions (2026-12-03)

- **Wait until priming finishes to transmit (switch, default off):** when on, only `$G0` status polls go out until the `$G0` mode bit 0 (priming) is clear and `prime_wait_s` (10 s) has passed. Settings reads, the `$G7`/`$G2` polls, the clock set and HA commands wait (commands are dropped with a log line). Until the first `$G0` arrives the state is unknown, so it holds too.
- **Poll, don't imitate the WiFi module.** The ESP32 sends `$G0,0` every 5 s when no status arrived, `$G7,0` once a minute and `$G2,0` every 5 minutes (all set at the top of the YAML). We don't answer `$F2` ourselves: a missed boot (ESP32 down, or starting late) would lose it, and boot A showed it isn't needed.
- **The ESP32 is powered from the spa (JP18, see 2.2)**, so it may miss the boot dump. Nothing may depend on catching it:
  - Clock: with Sync Spa Clock on, a `$G2` poll 10 s after the first status reply of the start-up, then every 5 min; the clock is set only when the reply shows it not set, 60 s or more out, or on another day (see Set Date/Time).
  - Status: polling.
  - Settings: read with `$A4` 15 s after start-up and every 10 min (see "Periodic settings check").
  - Only one `$A4` read is ever outstanding (the reply carries no address): the next goes out after the reply or a 1 s timeout, and stray replies are dropped.
- **Never send a control or setting that wouldn't change anything.** The firmware compares with the spa's current state first.

### 6.2 CalSpas manual findings (2026-12-14)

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
- **Device timeouts (defaults):** light 60 min, blower 15, jet low 60, jet high 15. Maximums: light 4 h, pump high and
  blower 1 h, pump low 2 h.
- **Panel icons:** Filter cycle 1-4, polling cycle "P", heater start-up.
- **Other menu items:** panel lock cancel procedure, Reset Wi-Fi, Service mode, Demo mode.
- **Filter cycles:** defaults FC1 8:00 AM for 2 h and FC2 8:00 PM for 2 h; FC3 and FC4 off; 15-minute increments.
  A purge cycle runs when the FC1/FC2 duration is zero.
- **Heating needs flow:** the heating system only works with proper water flow; a dirty filter makes the heater and
  pump work harder.

### 6.3 Learning Mode and cycle accessories (2026-12-14)

- **Panel presses on JP18:** a key pressed on the spa's own panel sends nothing on JP18. The only visible effect is the `$G0` status change (and `$A7` for settings). `$A0,0,<key>` is what the ESP32 or the app sends *to* the controller. So Learning Mode shows the effect of a press, not the press itself; the Learn Note (typed by hand) labels it.
- **Learning Mode** (switch, config category, off at boot): sends only `$G0,0` every 2 s (`learn_poll_s`; every 15th is `$G7,0`), no commands, reads or clock writes. Logs each `$G0` frame with a change outside `learn_ignore_masks` (at INFO), first `Status format is: <type>,<constant>,<F1>,...,<F6>   Ex: "$G0,0,00,01,00,10,64,00"`, then the first frame as `Recd Status Msg: $G0,0,...` (trailer removed), and after that each changed frame, then per changed field `Change in $G0 status: Field N changed from a to b. Bits changed: 0xNN`; other frame types the same way, `$A7` frames are stored by register address and logged as `Recd $A7 Msg: ...` followed by `Change in $A7 announcement: Reg 0xNN changed from a to b. Bits changed: 0xNN` for each register that differs from its last stored value (a register seen for the first time is stored without a change line), `$G2` not at all. Start with the setpoint well below the water temperature, pumps, recirculation and light off, and no filter cycle running.
- **Jet 1 (pump 1)** (`pump1_*` in `esphome-neo-core.yaml`): `$G0` F2, mask 0x03: 0 off, 1 low, 2 high (3 never seen). One Jet 1 switch = High only (Low is "Recirculation Active"). Changing state presses key 0x00 once, waits 1.5 s for the status frame, and repeats until the target state shows (max 4 presses).

### 6.4 Registers 0x43 and 0x7E: what we know (2026-12-15)

Both used to have an HA entity. Both were removed on 2026-12-15 because neither tells the user anything and nothing in the firmware depends on them.

**Register 0x43, "Spa Counter" (entity `sensor.outside_hot_tub_spa_counter_0x43` removed)**
- A counter of unknown meaning. It rises in steps of 6: on 2026-12-04 it read 12, 18, 30, 66, 72, 78, 90 (decimal). It rises at power-ups, and also with panel menu use, some of the rises with no restart.
- Seen: a boot dump on Dec 3 had 0x43 = F4 (was EE: +6). The counter stayed at 12 through the night of Dec 3 to 4 although the panel misbehaved, so it did not show a restart (see the 2026-12-04 lockup notes).
- History: the first beta (commit `50b33d4`) treated it as a boot counter, to set "Last Spa Reboot". Commit `25f8a7b` renamed it "Spa Counter" once that proved wrong.
- How it is read: as part of the settings read (`$A4` of 0x3C-0x8B) at start-up and every 10 min. Last Spa Boot comes from other evidence (clock weekday 9 and the register dump).
- The firmware only writes a DEBUG log line when it changes: `Register 0x43 counter <old> -> <new>`. There is deliberately no HA entity for it.

**Register 0x7E, "WiFi module flag" (entity `binary_sensor.outside_hot_tub_wifi_module_present` removed)**
- Observed: 0x7E = `00` after boots without a WiFi module answer, and `01` after boots where the real WiFi module answered the spa's `$F2,0` probe (`$F2,0,6E`). Seen over 7 boots; the meaning is inferred, not confirmed.
- We do not set or fake it. The ESP32 on JP18 does not answer the `$F2,0` probes, and the spa accepts commands and answers polls anyway, so the flag is not needed here.
- It could still matter in some way we do not understand (for example for a feature that only a real WiFi module uses). Nothing is claimed beyond what is listed above.
- Nothing in the firmware reads it.

### 6.5 Periodic settings check (every 10 min)

The firmware re-reads the spa's settings block on a timer. The interval is the substitution `settings_read_s` (600 s = 10 min) in the settings block at the top of `esphome-neo-core.yaml`; the first read runs 15 s after start-up (`startup_read_s`).

**What it reads:** registers 0x3C-0x8B as 8 `$A4,0,0A,<start>` reads of 10 registers each (starts 3C, 46, 50, 5A, 64, 6E, 78, 82), one at a time through the read queue. That block holds the user settings: device timeouts (0x46-0x49), Silent Time (0x54-0x58), Energy Interval (0x59), setpoint (0x5E), heat mode (0x5D), Filter Cycles 1-4 (0x5F-0x72), units (0x73), rotate display (0x74), language (0x75), panel lock (0x86) and No Heat Time (0x87-0x8B), plus the counter at 0x43 (not a boot counter; logged at DEBUG only). Registers 0x06/0x07/0x09/0x1A-0x1D are outside this block (the daily register check covers them). The read costs 8 short request/reply pairs, about 650 bytes per 10 min (estimated from frame lengths, not measured).

**Why it exists, and what was learned**
- **The spa does not announce everything (Confirmed, Dec 3).** `$A7` announces setpoint, heat mode, units, timeouts, 12/24 h, rotate and language, from any source including the panel. A panel change to a schedule (Filter Cycles, Silent Time, No Heat Time) announces only the days register (0x5F, 0x64, 0x69, 0x6E, 0x54, 0x87); the start time and length change silently. Example: 2026-12-03 13:35:20, `Register update: filter 1 days = 01`, nothing for the times. The periodic read is the only way HA learns of those edits.
- **Announcements can be missed (Assumed, by design).** If the ESP32 was down, rebooting or busy when an announcement went by, nothing repeats it. The next read puts HA back in sync.
- **Start-up needs a fill.** After a boot the ESP32 knows no setting until it has read them, and the number, date-time and schedule entities are built from that copy.
- **Panel schedule changes can take up to one interval to appear.** A separate re-read 20 s after a days announcement existed until 2026-12-15 and was removed (owner: schedules rarely change, not worth the extra reads). Changes made from HA appear within about 1 s because every write is read back about 1 s later.
- **One read at a time.** The `$A4` reply carries no address, so a read goes out only after the previous reply or `read_timeout_ms`. Overlapping reads gave bogus values on 2026-12-08.
- **No fallback** (removed 2026-12-29, Tim): `$A4` has been reliable, so the firmware never falls back to `$G8` or `$G9`.
- **Trade-off.** A shorter interval shows panel schedule edits sooner but adds bus traffic; a longer one does the opposite. 10 min was chosen as the compromise and kept on 2026-12-15 (hourly was considered).
- **History.** On 2026-12-14 the owner asked to merge the earlier 5 min and 30 min reads into this single 10 min read. The full 256-register read is done once a day by the 6 AM `regwatch` cron, for the development period.

### 6.6 Pipe freeze protection (2026-12-16)

`pipe_freeze.yaml`, built when `pipe_temp_sensor` names a Home Assistant sensor (degrees F). Every 10 s: protection on, pipe temperature valid and below the trigger (default 50 F), bus OK, control enabled, not Learning Mode or priming, and Jet 1 off by `$G0` -> one `$A0,0,00` key press (off -> low). Runs during Silent Time. No other frame is sent; the spa's heater and jet timer do the rest. After Jet 1 stops it waits `pipe_freeze_cooldown_min` (5) before pressing again. Not yet tested on the spa: a press to Low during Silent Time, and how long Low runs.

### 6.7 Freeze Warning (2026-12-15)

Binary sensor "Freeze Warning" (device_class problem). On when the spa's water temperature reads below `freeze_warn_f` (55 F); off again at `freeze_clear_f` (57 F) or above, so it does not flap. Both are in the settings block. It uses the firmware's internal water temperature, which is always in F whatever the panel shows. With no valid reading (bus silent) the state is left as it was and it never turns on. A WARN line is logged when it turns on and an INFO line when it clears. It counts as a Critical Hot Tub Alarm; all alarms and their levels are listed in the README ("Alerts").

**Limit (important):** the spa's temperature reading freezes while the pump is off (README, "Temperature lag"). So the sensor only sees cooling after a pump has run: a filter cycle, an Energy Interval run, heating, a jet, or the spa's own freeze protection (the manual says the spa runs the jets by itself when it gets cold; the manual's exact trigger is not confirmed here). A tub that cooled while idle shows up at the next run, up to one Energy Interval later. A pump that starts with cold water in the pipes can briefly read low (09:00 on 2026-12-15 read 69 F against a tub near 100 F), so a low reading right after a pump starts is not proof the tub is that cold. The thresholds (55 on, 57 off, set by the owner 2026-12-15) are deliberately well above freezing because the spa can sit off for hours, the air can be far below zero and the pipes can be colder than the sensor. The Energy Interval is set low so the pump (and a fresh reading) comes often.

Temp Stuck was removed on 2026-12-15 (replaced in purpose by the Heater Overheat bit; it also stayed on for 11 hours whenever the water sat above the setpoint with the pump off).

### 6.8 Settings reference (what each setting does)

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
| Learning Mode | Sends status requests only; logs what changed (see "Learning Mode") | `$G0`, `$G7` |
| Enable Hot Tub Control | Master switch: off = send nothing | ESP only |
| Sync Spa Clock (switch) | Keep the spa clock set from HA (see Set Date/Time) | `$S6` |
| Log Level, Restart ESP32 | ESP32 only | |

### 6.9 Finding your spa's keys and status bits

Different spas report things in different places. Use this to fill in `pump1_*` and `pump2_*` (and to add something else).

1. **Panel key code.** The code the panel sends for a button. Known on the tested tub: `0x07` light, `0x00` pump 1 (Jet 1; one key steps off -> low -> high -> off), `0x08` the Option output (pump 2 here). Another tub may use other codes (a blower, a waterfall, a second two-speed pump; one owner reports `0x01` for a real second pump).
2. **Status field and bitmask.** Where the spa says whether it is on. Turn on Learning Mode (Configuration section in Home Assistant): the ESP32 then sends no commands (only status requests) and logs each status change. Press the panel button and read the log:
   `Change in $G0 status: Field 2 changed from 00 to 01. Bits changed: 0x01`
   That means F2, bit 0x01. Press again for the next step: "Field 2 changed from 01 to 02. Bits changed: 0x03". All the bits that moved together form the mask (here 0x03, so the value 0, 1, 2 is the speed). The "field" number in the log is the F number, as in 3.1 and the `$G0` tables (the type is not numbered, F0 is the constant `0`, `<mode>` is F1, `<pumps>` F2, `<acc>` F3, `<heat>` F4, `<temp>` F5, `<filter>` F6), and it is the value for `pumpN_status_field`. On the tested tub: F2 bit 0x01 = pump 1 low (recirculation), bit 0x02 = pump 1 high; F3 bit 0x80 = light, 0x40 = ozone; F4 bit 0x01 = the Option output (pump 2 here). Your spa may differ: always check with Learning Mode before trusting these.
3. **Toggle or cycle.** A *toggle* (a light, an option output, a one-speed pump): the key flips it on and off. Use a plain template switch whose state is the status bit, like "Jet 2" and "Light" in `esphome-neo-core.yaml`:
   ```yaml
   switch:
     - platform: template
       name: "Waterfall"
       restore_mode: DISABLED
       lambda: |-
         if (!id(bus_ok)) return {};
         return (id(g0_raw)[4] & 0x01) != 0;      // status field F4, bitmask 0x01
       turn_on_action:
         - lambda: if ((id(g0_raw)[4] & 0x01) == 0) id(neo_key)->execute(0x08);   // panel key
       turn_off_action:
         - lambda: if ((id(g0_raw)[4] & 0x01) != 0) id(neo_key)->execute(0x08);
   ```
   A *cycle* (Jet 1): the same key steps through several states. The bitmask value gives the state number (0 off, 1 low, 2 high) and the firmware presses until the target shows. Copy `pump1_state`, `pump1_presses`, the `pump1_goto` script, the 1 s interval and the "Jet 1" switch in `esphome-neo-core.yaml`, and change the numbers.
4. **Two-bit values.** If the two bits are 0x03, a value of 3 is not expected: it is shown as unknown and the switch does nothing until the state is one of the known steps again.
5. **Reversed meaning is not supported.** If your low and high bits are the other way round, swap the state numbers in `pump1_goto`.
6. **Compile-time.** After editing a substitution you must recompile and flash. Entity names and ids change only when you change `name:` or `id:`.

### 6.10 To-do

- Device timeouts: re-test the `$T3` mapping and units (raw 15, 35, 30, 42 min vs the manual defaults: light 60, blower 15, jet low 60, jet high 15).
- Unknown panel commands: Cleaner Cycle register, Service mode, Reset Wi-Fi, Demo mode, the RETURN key code.
- Static photo of the tub as the card background.
- Filter-cycle day-mask (`$T9`) format is not settled; the owner to work with Claude to settle it (T9 from the ESP is unreliable; the read-back currently does not compare it). Reminder set for about Dec 24.
- **Special Temp** (one-time boost to 105 or 106 °F from the panel menu, then back to the normal setpoint): so far it can only be set on the panel. Setting it sends nothing on the bus, `$S3` above 104 is silently ignored (105 and 108 tried, no `$A7`), and full reads of 0x00-0xFF with it on showed no change (2026-12-04). Still to check: whether a boost really heats past 104 (start one with the water near 104 and watch the water temperature and heater bits), and whether the boost target is in registers above 0xFF. It appears this is not settable from the ESP32.
- Raw writes to the setpoint (0x5E) and heat mode (0x5D): untested. `$S3`/`$S4` are used instead; a raw setpoint write probably skips the 104 °F limit, so don't try it on a tub in use.
- Other tubs: another owner reports pump 2 = key `01` + `<pumps>` bit 2 (0x04); the firmware now takes these as `pump2_panel_button`, `pump2_status_field`, `pump2_status_bitmask`. Waiting for that owner to confirm it works.

### 6.11 Theory: `$G1` is a hardware map (2026-12-29, not confirmed)

`$G1,0,02,C0,51` is a controller broadcast sent once at boot, purpose unknown. It is not ASCII (`C0` is not printable) and not BCD (`C` is not a decimal digit). Theory: the three bytes are capability masks for the next `$G0` bytes, listing which bits exist on this build.

| `$G1` byte | Seen (this tub / old board) | Compared with `$G0` | Reading |
|---|---|---|---|
| F1 | `02` / `06` | `<pumps>` (F2): `0x01` recirculation, `0x02` Jet 1, `0x04` = the second-pump bit another owner reports | This tub has Jet 1 only. The old board also had a second pump. |
| F2 | `C0` / `C0` | `<acc>` (F3): `0x80` light, `0x40` ozone generator | Light and ozone fitted. `C0` is exactly those two bits. |
| F3 | `51` / `80` | `<heat>` (F4): known bits `D1` = `0x80` heater full power, `0x40` heater going to full power, `0x10` unknown, `0x01` Option output (Jet 2 here) | `51` and `80` are both subsets of `D1`. |

Does not fit cleanly: `51` leaves out `0x80`, which does occur in `$G0`; the mode byte (F1 of `$G0`) has no matching `$G1` byte; and with only two boards seen, a coincidence is possible.

Ways to test: get `$G1` from other owners (a real second pump should show `06`, no ozone should change `C0`); log the `$G1` masks next to the `$G0` bits seen set, and check that no `$G0` bit is ever set outside its mask.
