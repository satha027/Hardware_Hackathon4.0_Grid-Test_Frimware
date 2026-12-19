# Wiring and commissioning

Source: supplied GridTest specification section 5. MCU GPIO numbers below, not arbitrary connector positions. ULN2003 motor inputs have NOT been assigned. Neither axis may claim GPIOs by inference.

## Direct probes
Each documented probe passes through 2.2 kΩ protection. Idle input pull-up; no active-drive API enabled.

|Role|Global channel → GPIO|
|--|--|
|U1|1→8, 2→7, 3→6, 4→4, 5→5, 6→9, 7→19, 10→22, 11→23, 12→17, 13→16|
|U2|34→8, 35→7, 36→6, 37→0, 38→1, 39→2, 40→3, 43→9, 44→14, 45→15, 46→18, 48→20, 49→21, 50→22, 51→23, 52→17, 53→16|
|U3|14→8, 15→7, 16→6, 21→4, 22→5, 23→9, 24→14, 25→15, 26→18, 27→19, 28→20, 29→21, 30→22, 31→23, 32→17, 33→16|

Missing matrix channels: 8,9,17–20,41,42,47,54–64. Exact PCF8574 P0–P7 routing still unknown. LCD backpack d0–d7/en/rd/rs header labels do not represent eleven independently controllable PCF8574 outputs. Address scanning cannot recover that routing.

## Other peripherals
|Role|Signal|GPIO|State / notes|
|--|--|--|--|
|U1|U36 lid switch|21|NO to GND, input pull-up, active LOW; NOT axis endstop|
|U1|U37 lid switch|20|NO to GND, input pull-up, active LOW; NOT axis endstop|
|U1|Red LED|14|Active HIGH per schematic; starts off|
|U1|Green LED|15|Active HIGH per schematic; starts off; ready/moving policy not implemented|
|U1|Buzzer|18|Starts LOW; PWM patterns not implemented|
|U1|U4 aux|0,1,2,3|Not motor wiring evidence, not assigned to motor|
|U2|I2C SDA/SCL|4/5|Reserved; no bus operations while disabled|
|U2|MG90S signal|19|No PWM until calibrated|
|U3|U12 aux|0,1,2,3|Documented aux; explicit input initialization still pending|
|U1/U3|ULN2003 IN1–IN4|UNKNOWN|Motor outputs inhibited|

GPIO16/17 are probes, not UART0 console pins. Use native USB Serial/JTAG. Verify effective config and boot-ROM behavior; application settings cannot undo a ROM output that already occurred. GPIO9 is a boot strap: prevent attached DUT from pulling it LOW at reset. GPIO8 and GPIO15 also require ESP32-C6 strap-level review against the specific module datasheet; do not assume all probe levels are irrelevant at boot. Native USB signal pins must not be repurposed for coils.

## Power and electrical limits
User-specified ULN2003 supply is 5.05 V with common ground. Verify motor rating, driver board wiring, connector/rail current, decoupling and supply sag under two motors plus servo; software cannot certify these. Do not power motor coils from a 3.3 V GPIO. ESP32-C6 signals are not 5 V tolerant. Protect/translate I2C AND probe-side PCF8574 voltage domains, not just SDA/SCL. A 5 V PCF8574 with 3.3 V pull-ups may not meet its guaranteed HIGH threshold: use actual part data and appropriate level shifting. Diode/COM wiring on ULN2003 must follow its board documentation. Never use a powered DUT merely because series resistors exist. A gravity-loaded Z needs restraint: coil-off emergency stop can cause a fall.

## Rapid blinking / vibration troubleshooting
This source does not energize either motor. First verify which firmware/build and role are actually flashed; logs from an old image are not evidence about current source. For a separately commissioned motor implementation:
1. Verify IN1–IN4 continuity and electrical coil order from actual motor/board data; a wrong order commonly oscillates rather than rotates. Do not randomly swap probe assignments.
2. Measure 5.05 V at the driver under load and shared-ground continuity; rapid LED blinking may reflect supply reset/brownout. Capture reset reason and supply waveform.
3. Check compatible half/full phase sequence, enough starting torque, calibrated steps/revolution and an acceleration ramp. Twenty RPM is a request limit, not proven loaded torque capability.
4. Check jams, coupling, backlash and end travel with power isolated. Do not use lid switches as undocumented homing sensors.
5. Measure actual step timing and coils with instrumentation. Network ACK latency cannot diagnose coil phase timing.
