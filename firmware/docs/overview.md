# GridTest current overview

The authoritative entry point for application intent, build/test instructions and acceptance limitations is ../../README.md. The exhaustive original-file audit is file-audit.md; implemented wire behavior is protocol.md; wiring and troubleshooting are pinout.md.

## Current evidence
Source changes exist; no target compile or host execution has succeeded. Target build attempts stop at missing CMake on PATH. Syntax tool skips because no compile database exists. Behavior runner reports NOT RUN, not PASS. One ESP32-C6FH4 with 4 MB embedded flash detected on COM8; role unknown. No board flashed.

## Fixes and additions during audit
Explicitly budgeted 16 KiB network worker stack; bounded nonblocking TCP connect; EINTR handling and whole-frame send elapsed check; socket cleanup on release error; 32-byte SSID boundary; root duplicate-key and bounded lexical guard; network REBOOT inhibited; multicast/loopback server addresses rejected. Send calls remain bounded individually by socket timeout, so whole-frame wall-clock expiry can exceed the stated deadline by up to a blocking call; strict nonblocking sends still owed.

Added portable absolute-target motion planner (not connected to GPIO or JSON actuation), host C assertion tests (unexecuted), lexical frame guard, nonce-echo UDP discovery and Python responder, commissioning TCP monitor, digital 64-channel netlist simulator/tests, and local USB maintenance CLI. No physical stepping, I2C probing or servo motion is enabled. Motor calibration is not guessed. No hardware cutoff guarantee is claimed.

## New file inventory
- modules/motion.h,c: serialized single-owner absolute-target planner, canonical half-step coordinates, software acceleration/braking, soft bounds, reference/mode/inversion rules and latched stop. Unvalidated and unreachable from real motor outputs; not a completed motion integration.
- modules/frame_guard.h,c: allocation-free lexical preflight, depth and string constraints; parser remains cJSON, not a full replacement.
- interfaces/discovery.h and platforms/esp32/discovery.c: one-second broadcast challenge/offer; source-IP selection, no pairing/authentication. Used only by inhibited endpoint.
- interfaces/maintenance.h and platforms/esp32/maintenance.c: bounded USB line collection and help/status/redacted get_nvs/application-only reset/reboot. No second task accesses GPIO. Unsupported physical tests explicitly fail unavailable.
- tests/CMakeLists.txt and tests/unit/test_portable.c: compile actual policy sources with synthetic calibration inputs; test mask bit 63, replay, limits, retarget, inversion settings, e-stop and clock wrap. Not executed.
- tools/gridtest_server.py: discovery plus session-aware commissioning monitor. Replacement connection closes old writer; no active scan/stepper stress or production authorization.
- tools/scan_model.py: idealized digital connected components and netlist comparison; missing samples indeterminate; floating not established.
- tools/test_scan_model.py: healthy/open/short/missing/bit-boundary assertions, unexecuted.
- README.md: root usage/evidence/trade-offs; docs/protocol.md and docs/pinout.md: implemented behavior and electrical reference.

## Still incomplete
Authenticated runtime settings/OTA, paired discovery, independent safety/indication tasks, real-time motor adapters, motion NVS persistence and commands, full CLI tests, complete PCF8574/servo backends, hardware cutoff, full coordinator/stress suite, exhaustive command-schema tests, build verification and hardware commissioning. Existing implementation-status.md describes the previous increment; this overview supersedes its stale command/discovery/worker descriptions. No production-ready claim is supported.
