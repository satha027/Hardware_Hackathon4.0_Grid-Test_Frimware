# Real 8x8 matrix: bring-up, timing and demo

## Authority and implementation state
The latest user-measured map in tools/matrix.json supersedes the original PDF channel ordering and its 5 V backpack note. Actual backpacks are user-confirmed 3.3 V, common ground, 3.3 V SDA/SCL pull-ups. All 64 needle paths have 2.2 kΩ series resistors. Scope: unpowered bare PCB only. H1=0x26/0x3e, H2=0x25/0x3d, H3=0x27/0x3f. PCF ports P0=RS,P1=RW,P2=EN,P3=unused backlight,P4=D4,P5=D5,P6=D6,P7=D7.

43 direct channels (11 U1,16 U2,16 U3) +21 PCF ports =64. U2 GPIO16 is NOT a needle in this matrix. Row-major pin=(row-1)*8+column. C table firmware/bsp/matrix_map.h mirrors canonical JSON; tools/matrix_map.py regenerates it and an expanded JSON export. Generator has not run in this chat. Tests compare representative entries; a complete generated-artifact drift check remains needed. Schematic pin fields refer to Glyph module-board connector positions or H 16-pin headers, NOT ESP32 package leads. See MATRIX entries via Python for every coordinate/owner/label/address/bit.

## Power-up checklist
1. Disconnect DUT, motor and servo loads. Confirm 3.3 V at all PCF VCC pins and pull-ups before applying signals. Verify common GND across all three nodes. Do not use obsolete PDF +5 V backpack assumption.
2. Check every series resistor, adjacent needle isolation, header orientation and bed origin physically. Confirm no external power reaches DUT. P3 stays latch HIGH and is not sampled as a needle.
3. Boot each node with its matching APP_BOARD_ID. GPIO9 and GPIO8/15 strap behavior must be checked against actual module datasheet and attached circuit before reset. Native USB console only; GPIO16/17 remain signal pins where mapped.
4. U2 logs all ACKs from legal-address sweep. Exactly one member of each H address pair must respond. Both responding is ambiguous and fails initialization, not sorted guessing. No writes to unrelated responders.
5. Startup writes FF to known backpacks. Release ACK proves a transaction, not measured HIGH. With no intentional LOW stimulus, repeated READ_ALL must show all 64 channels HIGH. A stuck LOW anywhere aborts preflight before any drive.
6. Verify single-channel LOW with an instrument, software expiry, disconnect release and PCF fault behavior before trusting a board report. No external cutoff exists. A U2 reset can leave a latch LOW. A release NACK requires physical recovery, not another scan.
7. Motor supply checklist: user rail 5.05 V, common ground, adequate current/decoupling, correct ULN2003 diode/COM and coil order. Motor GPIO0–3 are reserved on U1/U3 but not activated. Gravity-loaded Z requires mechanical restraint. Servo GPIO19 remains disabled pending measured pulse limits and safe travel.

## Demo
Run `python tools/gridtest_server.py --scan-output good.json` on isolated hotspot; allow UDP8766/TCP8765 in firewall. Node discovery replies identify source IPv4 automatically. This server currently runs one scan, then remains as a monitor. Restart for each demo condition.
- Good fixture dimensions 45.5 x50.4 mm: N1 R2C1–R8C3 (9–59), N2 R8C1–R2C6 (57–14), N3 R6C5–R8C8 (45–64), N4 R6C8–R1C4 (48–4), N5 R3C3–R4C3 (19–27).
- Good: no OPEN/SHORT findings; singleton unused pads still monitored.
- Isolate power/contact, cut one trace, reinstall, scan: expected named OPEN endpoints.
- Isolate, bridge two named nets, reinstall, scan: deterministic SHORT endpoints and names.
- Isolate, remove bridge and replace board, rescan. Never solder on a powered bed.
- Missing row/invalid validity/asymmetric evidence is UNREACHABLE/INDETERMINATE, not a fake PASS. Floating voltage is not uniquely identified by digital continuity. Half-pitch displacement is not a valid integer permutation; simulated all-lost contacts is a conservative fault model, not a geometric prediction.

## Timing and electrical model
No finite successful-scan worst-case exists over unconstrained Wi-Fi/TCP. Deadlines bound attempted operations and abort, not a promise that every scan succeeds. OS scheduling and software release tasks are not hard realtime bounds.

Ideal one-byte PCF write/read each costs 18 SCL clocks (address+ACK, data+ACK/NACK), plus START/STOP/bus-free/driver overhead. Three port reads per row cost >=54 clocks: 0.54 ms at100 kHz, 0.135 ms at400 kHz. A release of three devices costs >=54 clocks; this implementation releases U2 before every drive plus at each row boundary, so actual bus counts exceed bare minima. PCF-driven row adds one byte write and selected-port readback (36 clocks). 400 kHz is a hypothetical calculation, not supported configuration for ordinary 100 kHz PCF8574 parts.

Coordinator row has drive ACK, parallel three-node READ_ALL, owner PING (to detect lease expiry), and parallel three-node release ACK, plus two 1 ms settle waits. Approximate successful row time is D+max(R1,R2,R3)+P+max(L1,L2,L3)+2 ms; startup includes three release/read baselines. At four 4 ms round trips plus2 ms settling, ideal64 rows is1.152 s before startup/bus/software overhead. At four10 ms RTT it exceeds2.688 s. These are assumptions, not measurements. Active row must finish sample+owner-confirmation within65 ms from command start; lease is80 ms, duplicates never renew. Network scheduling may abort valid hardware rather than fabricate a row.

The LOW path between two needles includes both2.2 kΩ resistors (4.4 kΩ), sink voltage and all parallel pull-up sources. Rise time after release depends on pull-up Thevenin resistance and total capacitance, not just2.2 kΩ. For a simple lumped RC, V(t)=Vdd*(1-exp(-t/RC)); reaching0.7Vdd needs1.204RC, 99% needs4.605RC. PCF quasi-bidirectional source is nonlinear, so this is illustrative only. At4.4 kΩ and1 nF, tau=4.4 us; five tau=22 us. One ms is a conservative initial setting, not proof for an arbitrary bed. Aggregate pull-ups on large nets can prevent LOW threshold even with correct copper; measure low voltage at worst fanout before reporting opens. Readback of PCF electrical pins is not an output latch register.

For under1.5s: use compact mask responses (implemented), parallel reads (implemented), TCP_NODELAY, quiet monitoring while scanning and stable local AP. Further batch ROW RPC can combine drive/settle/read for owner while other nodes synchronize, but must preserve one global driver and measured freshness; not implemented. Never overlap row drivers for throughput. Measure p50/p95/max and abort rate; no sub1.5s claim without measurement.

## Failure modes
|Symptom|Measured check / action|
|--|--|
|U3 LEDs blink, motor vibrates|Verify flashed build/role first: current motor backend is disabled. Measure rail for brownout, continuity/coil sequence and mechanical load; do not rename needle channels to compensate.|
|I2C NACK|Read complete ACK sweep, verify expected identity pair,3.3V supply/pull-ups/common GND. Both family addresses answering is ambiguous.|
|Bus stuck LOW|Stop scan; SDK bus reset/retry is attempted. Explicit manual9-clock recovery is not implemented yet. Release uncertainty requires physical recovery; no further drive.|
|All baseline LOW or intermittent|Remove DUT, inspect shorts/supply/pullups. No scan stimulus is allowed until stable HIGH baseline.|
|False opens on big nets|Measure LOW margins and aggregate pull-up loading; RC settling alone cannot fix DC divider error.|
|Timeout/expired row|No PASS result; release all and check RTT/load/lease. Do not just extend above100ms.|
|Wrong orientation|Compare metadata coordinates;90-degree simulated rotation tested. Physical half-pitch needs actual geometry/contact measurement.|
|OTA fails /2MB mismatch|No OTA updater is implemented. Detect flash per device and measure image/slot requirements; one COM8 unit reporting4MB does not prove all units. Never write guessed4MB table on2MB hardware.|
|Release NACK /U2 reset|Assume PCF may retain LOW. Recover/power-cycle fixture with DUT safe before rearming.|

## Validation owed
CMake missing on PATH still blocks target compilation. No host test run or physical scan has occurred. Bounded retries/SDK bus reset exist; explicit nine-SCL-pulse recovery, independent lid safety integration, complete whole-tree post-change review and measured timing remain outstanding. This document does not confer production qualification.
