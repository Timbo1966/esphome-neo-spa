# Auto-direction RS-485 boards on JP18: why they failed, and how to test

> **Development work in progress.** Analysis and a test plan; nothing here is a supported configuration yet.

Investigation of Dec 4 2026. Status: analysis plus a test plan; nothing here has been re-tested on the spa yet.
Claims are marked **Confirmed** (measured or logged), **Seen** (in a capture, once or a few times) or **Assumed**.

## 1. Short answer

- **The controller does not reply too fast.** It starts its reply 20-120 ms after the end of a request
  (section 2). Auto-direction boards hand the bus back in microseconds to about 1 ms. The margin is at least
  20x, so a fast reply is very unlikely to be the cause. **Confirmed** from device-side byte timing.
- **The likely root cause is the "1" bits.** Every auto-direction design we tried (U094 / CA-IS3082W, Atomic
  RS485 Base, MAX13487E) only actively drives the "0" level. A "1" is left to bias resistors. With the WiFi
  module on JP18 the pair is loaded to about 200-300 ohm, and idle A-B collapsed to **0.06 V** (Nov 30,
  **Confirmed**), well inside the receiver's undefined band (-200 to +200 mV). Our "1"s were never seen as "1"s.
  The MAX3485 with EN driven by the ESP32 drives both levels, which is why it worked first time.
- **Those failures were all with the WiFi module plugged in** (or on the RJ-45 pairs with the panel loading the
  line). Since Dec 3 the WiFi module is unplugged and idle A-B was 3.87 V without it. **An auto-direction board
  has never been tried on JP18 in that state.** That is the first test to run (section 4, test 1).

## 2. Controller reply latency (from the logs)

Two sources, both in `captures/neo-logs/`:

**A. Device-side byte timing (best evidence).** The raw byte log (Nov 30 and Dec 2, Y-cable with the WiFi
module) records, on the ESP32, the time from the last byte of one frame to the first byte of the next. It polls
every 20 ms, so each value is good to about +/-20 ms. Requests here were sent by the WiFi module; the controller
treats JP18 traffic the same whoever sends it.

| Request -> reply | Count | Gap min | Median | Max |
|---|---|---|---|---|
| `$G8,0` -> `$G8,0,<nn>` | 6 | 40 ms | 60 ms | 80 ms |
| `$G5,0` -> `$G5` | 5 | 40 ms | 40 ms | 60 ms |
| `$G3,0` -> `$G3` | 5 | 40 ms | 61 ms | 101 ms |
| `$G2,0` -> `$G2` | 5 | 80 ms | 100 ms | 100 ms |
| `$G7,0` -> `$G7` | 4 | 40 ms | 80 ms | 100 ms |
| `$A0,0,07` -> `$G0` | 2 | 120 ms | 120 ms | 120 ms |

So the shortest gap is somewhere between 20 and 40 ms. Even allowing for the 20 ms polling, it is never under
about 20 ms.

**B. Our own commands (Dec 2-4, MAX3485).** Time from the ESP32's "TX" log line to the "RX"/"PKT" line of the
reply, using the log host's timestamps (151 pairs): mostly 100-250 ms, median about 165 ms, longest about
390 ms (`$T7` -> `$A7`). About 20 pairs show 0-2 ms; those are log lines delivered together over WiFi, not real
replies (the reply cannot even be parsed until the next 20 ms pass). These numbers include our 20 ms polling and
the TX log is written after the frame finishes sending, so B agrees with A.

**How fast does a board need to release the bus?** At 9600 baud one bit is 104 us and one character is 1.04 ms.

| Transceiver type | Bus released after the last bit | vs. 20 ms reply |
|---|---|---|
| Transistor/RC auto-direction (M5 U094, Atomic RS485 Base, most cheap boards) | about 1 bit to a few bits (~0.1-1 ms) **Assumed** from typical circuits | 20-200x margin |
| MAX13487E | driver releases right after each high edge (microseconds) | huge margin |
| TI THVD1426 | driver active 0.8 us typ, 1.45 us max after each low-to-high edge | huge margin |
| One-shot hold boards (section 3, option 2) | the hold time, e.g. 2-5 ms | 4-10x margin |

Verdict: a too-fast reply is not the problem with this controller.

## 3. Better products

Key point from the datasheets: **the auto-direction ICs are passive-high by design.** The MAX13487E drives
the bus briefly on a rising edge, then disables and "allows the external pullup/pulldown resistors to hold the
bus in the high state"; the datasheet says the bias resistors are required (the EV kit uses 220 ohm up / 120
ohm termination / 220 ohm down). The TI THVD1406/THVD1426 work the same way (driver active about 0.8 us after
D goes high, then "releases the bus"; TI suggests a bias network on loaded buses). So a "higher quality"
auto-direction chip does not fix a heavily loaded bus by itself. What matters is how strong the bias is
compared with the load. Options, best first:

1. **Any auto-direction board, WiFi module unplugged, no 120 ohm terminator.** If test 1 passes, the U094 or
   Atomic RS485 Base may simply work as JP18 is now wired. Cheapest option. Breaks again if the WiFi module
   goes back in.
2. **"Hold" auto-direction: drive both levels for a whole frame.** A retriggerable one-shot (74HC123, or a
   diode + RC + Schmitt gate) fed from ESP32 TX holds DE/RE high from the first start bit until TX has been
   idle for about 2-5 ms. While held, the transceiver (e.g. the MAX3485 we already have) drives "1"s actively,
   exactly like today, but needs no EN GPIO. The controller's 20 ms+ reply leaves plenty of room. Works with
   the WiFi module in. This is what we'd build if a ready-made board isn't found; we have not found a retail
   module that documents this behaviour, so check any candidate's schematic before buying.
3. **MAX13487E / THVD1426 board plus strong bias (about 220-470 ohm) at JP18.** The datasheet-sanctioned way.
   With the WiFi module in, the bias has to beat its ~200-300 ohm load, which pushes our "0"s close to the
   driver's limit. Workable only without the WiFi module, in practice.
4. **Isolated auto-direction boards (e.g. M5 RS485-ISO / CA-IS3082W, Tindie isolated modules).** Isolation is
   nice next to a 240 V pack, but the U094 is this design and failed for the passive-high reason. Same caveats
   as 1 and 3.

Note on "hardware control": the current set-up already uses the ESP32's own RS485 half-duplex mode (the UART
toggles GPIO5 in hardware, no software timing), so it is as reliable as any auto board. Its only costs are one
GPIO and one wire. Option 2 removes those.

## 4. Possible causes and how to pin down the exact one

| # | Possible cause | Status |
|---|---|---|
| 1 | Passive "1"s swamped by bus load (WiFi module ~200-300 ohm, 120 ohm terminators, 330 ohm bias) | **Most likely.** Idle 0.06 V measured |
| 2 | Board's own bias too weak (typ. 4.7-20 k) or missing | Contributes to 1 |
| 3 | 120 ohm terminator on the auto board plus another one on the line | Possible; halves idle voltage again |
| 4 | Slow RC rise of the "1" edges at 9600 baud (bias x cable capacitance), bits sampled before the edge settles | Possible on long leads, unlikely on a short JP18 lead |
| 5 | Controller replies before the board releases the bus | **Ruled out** (section 2) |
| 6 | A/B swapped (a 00-byte stream with framing errors is the symptom) | Ruled out for receive; recheck per board, labels vary |
| 7 | Logic level: 5 V board fed 3.3 V, or 3.3 V TX not reaching the board's input threshold | Check per board |
| 8 | Board's receiver echoes our TX and confuses the firmware's idle-gap check | Possible, firmware side; would not stop the controller accepting frames |
| 9 | Ground: no common GND between ESP32/board and JP18, so common-mode drifts | Check (isolated boards need their bus-side GND to JP18) |
| 10 | Frame content or timing | **Ruled out**: frames were byte-identical to the WiFi module's, and the same frames work with the MAX3485 |

### Tests (in order; breaker OFF before plugging anything on JP18)

1. **Auto board, WiFi module unplugged, no bias, no other terminator.** Swap the MAX3485 for the U094 or
   Atomic base. Firmware: remove `flow_control_pin` (or point it at an unused pin). Send Light on/off and a
   `$G0,0`. Pass = the controller answers. If it passes, cause 1 is confirmed. If it fails, go to 2.
2. **Measure idle A-B at JP18 with only the auto board fitted** (multimeter, A red, B black). Want > +200 mV,
   ideally > 1 V. Then fit the WiFi module and measure again (expect ~0.06 V). This quantifies cause 1-3.
3. **Look at the "1" bits on the wire.** With a scope (or a cheap logic analyser on the board's RO pin of a
   second receiver), send a frame of `U` (0x55) bytes. A healthy "1" is as tall as a "0" is deep. Passive
   "1"s will show slow, low edges. Confirms cause 1 or 4 directly.
4. **Echo test.** Read back our own frame through the auto board's receiver (re-add the TX echo code from
   `docs/experiments.md`). Garbled echo with good "0"s = the "1"s are not reaching a valid level.
5. **Add bias step by step** (with the auto board): 1 k, 470 ohm, 330 ohm from A to 3V3 and B to GND, with and
   without the WiFi module. Record idle A-B and pass/fail. Finds the bias needed, and whether the "0"s still
   get through at that bias.
6. **Latency double-check (optional).** Re-enable the raw byte log with the MAX3485 and log the gap from our
   own TX end to the first reply byte. Expected 20-120 ms, as in section 2.

Expected result: test 1 passes with the WiFi module out and fails with it in, which settles cause 1. Then
choose between option 1 (keep the WiFi module out) and option 2 (one-shot hold board) from section 3.

## Sources

- MAX13487E/MAX13488E data sheet (Analog Devices): https://www.analog.com/en/products/MAX13487E.html
- ADI forum, MAX13487 drive behaviour and bias values: https://ez.analog.com/interface-isolation/f/q-a/597277/max13487-drive-behavior-on-rs-485-bus
- TI SLLA574, auto-direction THVD1406/THVD1426: https://www.ti.com/lit/SLLA574
- TI THVD1426 data sheet: https://www.ti.com/document-viewer/THVD1426/datasheet
- Our logs: `captures/neo-logs/neo-hot-tub-20261130.log`, `-20261202.log` (raw byte gaps), `-20261202..04.log`
  (TX -> reply); history in `docs/neo-protocol.md` (section 1 and the timeline) and `docs/neo-top-panel.md`.
