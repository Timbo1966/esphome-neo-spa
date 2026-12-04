# Waterway NEO 1500: RJ-45 topside panel cable

This is incomplete because I pivoted to the easier JP18 integration. The top panel held the bus down when it wasn't transmitting. So sharing it with an ESP32 was impossible without disconnecting the top panel completely, or an ugly hack like using relays or some such to disconnect the top panel momentarily while the ESP transmits. All work on this path was abandoned because I could not transmit with the panel connected.

Earlier work (Sep-Nov 2026), before we moved to JP18. Framing is the same as JP18; see [neo-protocol.md](neo-protocol.md) section 1. JP18 is the supported path; this is reference only.

The topside panel connects with a 4-pair RJ-45 cable: 2 wires 5 V, 2 wires ground, and two data pairs that carry **different buses**. Same framing as JP18, but A/B are reversed relative to the intuitive wiring. Crosstalk from the busy pair shows up on the quiet one, so a tap on the green pair also hears status frames. It is not line noise or a wiring fault. Testing was performed with a Y-cable so the top panel was connected along with the ESP32.

## 1. Status bus (ORANGE pair)

- **Transmits:** the controller, and the panel for `$H6` acks.
- **When:** `$G0` about once a second **only while the panel is awake**, otherwise silent. `$A7` + `$H6` when a setting changes.
- **Carries:** the same `$G0`, `$G2` and `$A7` frames as JP18 (neo-protocol.md section 2.4), plus `$F0`, `$F2` and `$G1` at power-up.
- Early mistake: the `$G2` day-of-week field was first read as the hour, which made the clock look about 9 h off.

## 2. Command bus (GREEN pair)

- **Transmits:** the panel only, when a button is pressed or at panel power-up.
- **The panel's transmitter holds this line all the time.** Our `$S3,0,68` was ignored with the panel connected, and **accepted (setpoint became 104 °F) with the panel's side disconnected** (Oct 2026). That was our only transmit success before the MAX3485.

| Frame | Meaning | Confidence |
|---|---|---|
| `$A0,0,<control>` | button presses; `07` light, `02`-`06` unidentified | Confirmed (panel) |
| `$S3,0,<value>` | Set Temp, e.g. Temp Up 101 -> 102 sent `$S3,0,66` | Confirmed (panel) |
| `$S6,1,D,...` | Set Date/Time (from an early capture in the old config header) | Inferred |
| `$S4` | Set Heat Mode (neo-protocol.md section 2.6) | Confirmed (panel) |
| `$I0` | unknown | Unknown |
| `$G0,0` `$G2,0` `$G1,0,2,7000` `$A7,0,<len>,<addr>` | panel power-up requests for status, clock, identity and register blocks | Confirmed (panel) |

## 3. What a panel button does on the wire

Temp Up from 101 to 102 °F:
```
Panel      -> GREEN  : $S3,0,66,!,AA,55
Controller -> ORANGE : $A7,0,01,5E,66,!,AA,55     announcement: new setpoint
Panel      -> ORANGE : $H6,0,00,!,AA,55           ack
```

## 4. What reaches the bus from the panel, and what doesn't

- Single-register settings changed on the panel (setpoint, heat mode, °C/°F, 24 h, rotate view, language, timeouts) produce an `$A7` announcement.
- **Schedules changed on the panel (filter, silent, no-heat) produce no bus traffic**, yet the new values are in the next boot dump. Also silent: menu navigation, special temp (105/106), demo mode, Serenity start. The app writes schedules with `$S5`/`$A9` on JP18, so the panel probably uses a path we haven't seen. Unresolved, and no longer blocking.
- Changing units on the panel converts the setpoint (102 °F -> 39 °C, Dec 2).
- **Filter cycle on the panel (2026-12-03, checked with `$A4` reads on JP18):** FC2 start 6:45 PM -> 7:45 PM. Leaving the day screen (no change) announced the days register `$A7,0,01,64,7F`; the new start time was **never announced** and was only in the registers after leaving the filter menu (a read 0.2 s after the days announcement still showed 18:45). So a days announcement is a hint to read the cycle, but times change silently.

## 5. Results from the panel-cable period (Oct 2026, auto-direction transceiver)

| We sent | On | Panel | Result |
|---|---|---|---|
| `$A7,0,01,5E,68` | JP18 | awake | Ignored |
| `$A7,0,01,5E,68` | ORANGE | awake | Ignored |
| `$S3,0,68` | GREEN | connected | Ignored (the panel holds the line) |
| `$S3,0,68` | GREEN | panel side disconnected | **Accepted: setpoint 104** |
| `$S3,0,64` | JP18 / ORANGE | awake | Ignored |
| Light sweep `$A0,00..FF,07` | JP18 | asleep | No response |

The JP18 failures here were the auto-direction transceiver, not the frames (and `$A7` is never a write). The same commands now work on JP18 with the MAX3485. The GREEN pair success worked because nothing else was loading the line.

---

