# GridTest source audit

## Evidence and scope
Audited the authored files in D:/Projects/my_firmware, not a nested gridtest project. Source references below refer to the pre-fix snapshot supplied in this conversation. Reference PDF and its text sidecar are preserved. Generated main/firmgen_sources.cmake is classified but intentionally not read or manually maintained. No board was flashed. Detection found one ESP32-C6FH4, 4 MB embedded flash on COM8; its U1/U2/U3 identity is not established. A target build failed before compiler execution because CMake was not on PATH. Findings are inspection results, not runtime reproductions.

## Findings
|ID|Severity|Evidence|Consequence / treatment|
|--|--|--|--|
|A01|High|gridtest_port.c:59,163,209; app runs on app_main task|Nested frame/output/envelope arrays exceed 6 KiB before parser/library frames; default main-task stack is not demonstrably sufficient. Move socket service to an explicitly budgeted worker; measure stack before acceptance.|
|A02|High|gridtest_port.c:347|Blocking connect has no explicit connect deadline; receive/send timeouts do not prove connect bounded. Use nonblocking connect plus select/SO_ERROR.|
|A03|High|gridtest_port.c:175–197,237|Lid sampling depends on connected socket loop; network writes, self-test and reconnect stop sampling. Not usable as a motion safety interlock. Outputs remain inhibited; independent interlock ownership still required.|
|A04|Medium|gridtest_port.c:352 before close at354|Release failure returns without closing socket. Close before propagating fatal release failure.|
|A05|Medium|gridtest_port.c:56–73|Parser accepts duplicate keys, escaped embedded NUL strings, arbitrary nesting within cJSON limit and unknown fields. Session sequence can be consumed for non-string cmd. Add envelope validation before sequence mutation; strict command schemas remain required.|
|A06|Medium|gridtest_port.c:78|latency begins after JSON parse/sequence validation, not complete-frame receipt. Label/fix timing origin.|
|A07|High|gridtest_port.c:149–168|Unauthenticated network REBOOT enables denial of service. Gate privileged commands until local pairing exists.|
|A08|Medium|runtime_config.c:35–39,46|Raw C struct blob depends on ABI padding; config_v1 is a key name, not an explicit schema/checksum. save API has no runtime caller. Do not claim usable runtime configuration or portable persistence.|
|A09|Medium|runtime_config.c:20–21|IPv4 validation excludes zero/broadcast but permits multicast/loopback as remote endpoint. Reject non-unicast server addresses.|
|A10|Medium|gridtest_port.c:307|Rejects valid 32-byte SSID despite destination being fixed-width, not NUL-dependent. Fix boundary; WPA2 password policy remains 8–63 bytes.|
|A11|Medium|gridtest_port.c:243 and send_text:45|EINTR treated as fatal. Whole-frame send has no elapsed-time bound; a slow receiver can prolong writes despite per-call timeout. Add an absolute whole-frame deadline.|
|A12|Medium|gridtest_port.c:214–258|No heartbeat/handshake/frame deadline: silent and slow-drip peers can retain session indefinitely. Keepalive is not application heartbeat.|
|A13|Medium|gridtest_port.c:262–273|TWDT covers connected service only, not connect/backoff; pre-existing main-task subscription could persist outside service. Do not describe as system-wide progress supervision.|
|A14|Medium|board_hal.c:19–34|valid indicates configured readable channel, not independent electrical validity. No readiness latch after release failure. Read API needs persistent fault state.|
|A15|Low|board.h:9–20|Role maps match supplied section 5: 11/17/16 direct channels, no within-role GPIO duplicates. Hardware mappings are untested. No motor pins may be inferred from auxiliary headers.|
|A16|Medium|overview.md vs implementation-status.md|Network descriptions and command examples contradict implementation. Replace overview with one authoritative status and protocol link.|
|A17|High|No motor/expander wiring or servo calibration|Cannot safely claim complete 64-channel test or physical motor control. Inhibits are functional safety gates, not completed acceptance.|

## Every existing file
- `CMakeLists.txt`: root ESP-IDF project; adds firmware component directory, selects main and names gridtest. Owns no hardware. Requires activated SDK/toolchain.
- `main/CMakeLists.txt`: compatibility component depends on firmware; contains no application entry.
- `main/firmgen_sources.cmake`: generated source manifest owned by tooling, not application source; excluded from manual audit/edits.
- `firmware/CMakeLists.txt`: explicit application/platform/portable source registration and SDK dependencies. Must be updated when adding portable modules in this standalone layout.
- `firmware/app/app.c`: app_start calls platform run once. No allocation/concurrency of its own.
- `firmware/app/app.h`: startup contract. Previously describes only read-only operation; must remain honest about inhibits.
- `firmware/platforms/esp32/entry.c`: sole app_main, delegates app_start. Must not be duplicated by generated entry glue.
- `firmware/interfaces/gridtest_port.h`: platform run lifetime contract, no vendor types.
- `firmware/platforms/esp32/gridtest_port.c`: monolithic GPIO initialization, network, parser, self-test orchestration and watchdog scope. cJSON owns temporary tree per command and is deleted on visible success/sequence rejection paths; no obvious per-request tree leak found. Socket leak A04 and stack risk A01 are concrete. Single task means current protocol state has no inter-task data race, but does not provide independent lid safety.
- `firmware/interfaces/board_hal.h`: direct probe release/sample contract. Caller owns sample buffers; max 17 direct samples.
- `firmware/platforms/esp32/board_hal.c`: GPIO input-pullup and sequential read implementation; no active-drive API. GPIO safety depends on actual circuit and boot behavior. No heap allocation.
- `firmware/bsp/board.h`: compiled role-specific global-channel/GPIO tables. U2 direct probes retained even though latest prose emphasizes servo/expanders. Does not assign motor pins. Static header tables duplicate read-only data in consumers.
- `firmware/configs/app_config.h`: ignored local credentials, compile-time role, timing and peripheral pins. Must not be shared with real credentials. Feature flags previously did not prevent users enabling unsupported functionality.
- `firmware/interfaces/runtime_config.h`: configuration struct plus NVS load/save contracts; save is not exposed by a maintenance command.
- `firmware/platforms/esp32/runtime_config.c`: one blob load/commit, no automatic erase, closes handles on visible paths. Defaults for absent data; invalid stored data fail closed. No task synchronization, so future concurrent writers need single-owner service.
- `firmware/modules/protocol_engine.h`: session state and public sequence API; no SDK dependency. Not authentication.
- `firmware/modules/protocol_engine.c`: rejects zero/nonmonotonic sequence and mismatched sessions; reconnect clears state. UINT32_MAX requires reconnect. No duplicate-result cache. Single-owner precondition.
- `firmware/modules/self_test.h`: bitwise sample classification contract; caller must supply real repeated observations.
- `firmware/modules/self_test.c`: stable LOW/intermittent classification; no allocation, state or timing. Cannot distinguish grounded DUT net from MCU fault.
- `sdkconfig.defaults`: USB Serial/JTAG application console and no secondary console; does not prove boot ROM output routing or effective generated config.
- `.gitignore`: excludes local credentials, build directories, generated sdkconfig and managed dependencies. No repository is presently established; ignore rules alone are not encryption or access control.
- `firmware/docs/overview.md`: original build/safety overview, stale command/network examples (A16).
- `firmware/docs/implementation-status.md`: honest list of previous partial work, unexecuted tests and blockers; superseded incrementally by this audit/change log.
- `sources/GridTest_FirmGen_ESP32C6_Specification.pdf`: supplied hardware/behavior reference, unchanged.
- `sources/GridTest_FirmGen_ESP32C6_Specification.pdf.txt`: extracted reference text already reviewed; unchanged, not hand-edited.

## Fix status after source edits (not compiled)
A01: network service moved to an explicitly configured 16 KiB ESP-IDF task stack; actual high-water margin still unmeasured. A02: nonblocking connect/select/SO_ERROR with 3 s timeout added. A04: socket close added before fatal disconnect-release return. A05: allocation-free depth/string guard and root duplicate-key rejection added, and command type checked before consuming sequence; complete strict schemas still missing. A06: timing starts at reply entry, before parsing. A07: network REBOOT now refuses authorization; local USB reboot provided. A09: multicast/loopback/zero server ranges rejected. A10: 32-byte SSID accepted. A11: EINTR and elapsed send check added; per-call blocking can exceed remaining whole-frame budget, so strict nonblocking send is still owed. A12: 2 s incomplete-frame and 6 s accepted-command idle limits added; full outbound heartbeat still pending. A14: HAL readiness latch clears validity after failed release. A16: overview replaced with current evidence and authoritative links. Other findings remain open, not silently passed.

## Acceptance
No source finding proves real motor behavior, supply integrity, physical cutoff latency or mechanical safety. A gravity-loaded Z axis may descend when coils are cut; mechanical restraint is required. No existing code can explain a physically vibrating motor because this project has never implemented or enabled motor outputs. Diagnose the flashed image identity and actual coil wiring before attributing vibration to this source.
