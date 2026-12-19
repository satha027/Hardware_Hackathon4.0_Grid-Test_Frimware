# Matrix implementation review and verification record

## Scope/evidence
Newest matrix/user electrical facts supersede all earlier read-only status notes and obsolete channel maps. Physical drive dispatch is enabled in source, not yet compiled/flashed. No host process execution tool is available here. Builds were attempted through the dedicated tool and blocked before compilation: CMake missing on PATH. Therefore zero-warning, no-race, real-hardware success and sub1.5-second claims are NOT established.

## Changed files and exact fix locations (symbols are stable references)
|Severity|File / symbol|Issue and applied fix|
|--|--|--|
|Critical|bsp/board.h, matrix_map.h|Old logical channels wrong for perfboard. Replaced with 64 row-major entries from canonical tools/matrix.json. Duplicate resource/channel case labels fail compilation; static assertions verify bounds, P3 exclusion, peripheral masks and11/16/16/21 counts.|
|Critical|platforms/esp32/board_hal.c board_hal_drive|No active driver/timeout existed. Added serialized LOW-only GPIO/open-drain selection and PCF backend, break-before-make and nonrenewable80ms software lease; task independent of socket owner. No external cutoff guarantee.|
|High|board_hal.c board_hal_init/release_locked|I2C init could leave direct pins unconfigured; direct GPIO release now precedes I2C discovery. Release failure faults/aborts, rather than pretending electrical HIGH.|
|High|gridtest_port.c SELF_TEST|Old self-test sampled obsolete GPIO-only array including non-owned resources. It now samples complete HAL mask, including all21 PCF channels.|
|High|gridtest_port.c READ_ALL|17-entry array could not hold37 U2 channels. Increased to37, switched to compact mask result to avoid JSON frame overflow.|
|High|gridtest_port.c HELLO|Owned mask accidentally covered all64 after shared-table migration. Filtered by owner.|
|High|tools/gridtest_server.py Node.request|Concurrent requests used mutable self.seq for pending cleanup. Serialize per node and capture immutable sequence for cleanup; scanner pauses liveness monitoring.|
|High|tools/matrix_scanner.py Scanner.scan|Timeouts and cancellation could leave uncertain ownership. Positive all-node release barriers; shield final cleanup; generation check each row;65ms coordinator deadline plus owner active check rejects expired rows.|
|High|tools/matrix_scanner.py report|Old expected-net analysis ignored unused pads, hiding phantom shorts. Added singleton nets for every unused channel, reciprocal evidence validation before union-find, deterministic metadata-rich faults.|
|Medium|pcf_port.c pcf_port_init|Sorted ACK addresses would misassign hardware. Select exact H-specific normal/A address pairs; reject both/none; write only matched devices; log legal-address sweep.|
|Medium|pcf_port.c pcf_port_drive|PCF readback is not a latch register and connected LOW nets need not equal commanded byte. Verify selected LOW only; release ACK and preflight HIGH measured separately. P3 always retained HIGH.|
|Medium|pcf_port.c pcf_port_recover|Recovery now removes SDK device/bus ownership before9 open-drain clocks and STOP, then reinitializes. Failed recovery does not authorize another drive. SDK reset also attempted in retry path.|
|Medium|tools/test_matrix.py|Added64-entry C/JSON drift check, exact fixture,5 opens,10 shorts, unused bridge, rotation/lost-contact model and GPIO/PCF baseline stuck-low cases. Tests written, not run.|

## Remaining issues / acceptance blockers
- **High:** independent lid safety service is still absent; current lid events depend on TCP loop. Coordinator does not currently require fresh lid authorization. Use no moving machinery with scans; motion remains disabled. This is not closed by source lease logic.
- **High:** software expiry can be delayed by a mutex-held I2C operation/recovery or scheduler stall. PCF latches survive MCU reset. An80ms requested lease is not a proved100ms physical maximum. User accepted this weaker model; instrumentation/bench checks still owed.
- **High:** server trusted-LAN protocol has no authentication or global arbitration against a second malicious/misconfigured coordinator. One legitimate scanner serializes its own drives; independent nodes cannot prove global single ownership by themselves.
- **High:** strict parser command schemas and scan/row IDs are not implemented; correlation is session/seq only. Sequence policy rejects duplicates without cached response. U1/U3 autonomous release can expire during a slow read round, causing abort via owner check, but a full synchronized sampling guarantee needs more evidence.
- **Medium:** full I2C sweep can take112*timeout plus SDK overhead; recovery is bounded in loop counts but no hard wall-clock guarantee. Active-drive timeout task can wait behind read mutex; no ISR I2C is used.
- **Medium:** pcf init error retains some allocated handles until restart/recovery; no repeated init allocation loop occurs, but complete teardown on partial initialization remains owed.
- **Medium:** HAL release ACK is output-configuration/transaction evidence, not independent open-circuit proof. Preflight repeatedly measures actual HIGH to detect stuck-low; DC threshold limits under large fanout remain unqualified.
- **Medium:** stale earlier README/protocol/status/audit files describe old map; newest matrix-bringup.md and this document take precedence. Complete whole-tree rewrite/review is not finished.
- **Medium:** Python JSON parser does not yet reject all duplicate keys or validate every response field type. No host tests have executed to expose parser/concurrency mistakes.
- **Medium:** nominal400kHz calculations are not approval for original PCF8574. Default100kHz only.
- **Medium:** user requests measured exact successful worst-case Wi-Fi time; impossible without bounded network/scheduling assumptions. Documentation gives explicit operation model and abort thresholds instead.
- **Medium:** source generation script exists but was not executed; delivered header transcribed from same JSON. Drift test is unexecuted. matrix_expanded.json is generated on script execution, not claimed present.

## New-file responsibilities
- tools/matrix.json: canonical physical rows, measured port routing, address alternatives, connector references and exclusions.
- tools/matrix_map.py: validates/expands manifest, exposes Python metadata, generates C and expanded JSON.
- firmware/bsp/matrix_map.h: delivered C representation used by all roles.
- interfaces/pcf_port.h + platforms/esp32/pcf_port.c: serialized U2 I2C backend and bus recovery.
- tools/matrix_scanner.py: physical scanner and explicit simulation transport; named reciprocal connectivity analysis.
- tools/test_matrix.py: physical-fixture digital regressions and actual Python scanner simulation.
- tools/scan_cli.py: simulation/fault-injection entry; emits JSON without claiming physical measurements.
- docs/matrix-bringup.md: electrical bring-up, fixture demo, RC/performance model and troubleshooting.

No claim is made that every requested issue has been found or fixed. All physical behavior, compiled static assertions, tests, timing and resource use remain pending verification.
