# Implementation status — requested production expansion

This delivery is incomplete and is not production-qualified. The active tester must remain disarmed.

## Changes implemented, not compiled
- Portable protocol_engine: nonzero random connection identity, HELLO gate, strictly increasing uint32 request sequences, replay rejection and reconnect reset.
- Portable self_test: repeated released-input samples classified as stable LOW or intermittent LOW against expected HIGH. Three samples, 10 ms apart. Reports PASS/FAIL/SKIP; release failure means SKIP, not PASS.
- NVS runtime_config adapter: validates a complete configuration blob and commits with nvs_commit; no destructive NVS erase on failure. Load falls back only for absent data, not corrupt data. Save API exists, but no maintenance command invokes it yet.
- Endpoint now uses the explicitly configured server IPv4 rather than DHCP gateway.
- TCP keepalive, bounded framing, session-tagged correlated responses, handler latency_us and exponential reconnect delay with jitter.
- Connected-session TWDT subscription, periodic RSSI/heap/stack logging; TWDT subscription is removed on session exit if added here.

## Important limits still outstanding
- No independent 100 ms physical cutoff demonstrated. No active DRIVE_LOW implementation is enabled, and no distributed coordinator exists. TWDT is not an output cutoff.
- board_hal now has an independent vendor-neutral interface and ESP32 backend. wifi_tcp_client and JSON dispatch are still combined in the existing platform adapter, not separate requested components.
- NVS BOARD_ID mismatch with compiled wiring is explicitly refused; runtime role switching is not implemented.
- NVS settings have no user-facing runtime update command; static IP configuration is not implemented.
- READ_ALL includes per-pin channel/GPIO/HIGH entries and sample-start timestamp_us, in addition to levels/valid masks. Samples are sequential. Responses are session/seq correlated but not a complete uniform ACK/NACK schema. Commands require HELLO, seq and session.
- REBOOT now releases direct probes, attempts a response and restarts only if release succeeded. SET_RESULT/PWM tone patterns, auxiliary GPIO initialization, hardware cutoff, OTA table and global coordinator remain unimplemented. Optional expansion and servo remain disabled.
- Wi-Fi reconnect is polling-based, not event-driven. Connect deadline is not independently bounded by an explicit nonblocking-connect state machine. RSSI monitoring only runs in connected TCP service.
- cJSON dynamically allocates; allocation failures reject requests, but a formal bounded allocator and fragmentation strategy are not implemented.
- Existing compiled board tables retain pin values; no full migration to APP_* per-channel macros was done.
- Existing read-only overview describes the original baseline; this document records subsequent changes and takes precedence for these changes. No tests have executed. mcu_check was attempted but skipped because reconfiguration failed before a compile database could be produced.

## Current protocol use
On connection expect SESSION with session identifier, followed by HELLO. Server must send:
`{"cmd":"HELLO","session":<advertised-id>,"seq":1}`
Then use increasing sequence numbers for PING, GET_CAPS, SELF_TEST, READ_ALL, RELEASE or RELEASE_ALL. Other commands return commissioning read-only error. Unknown/unavailable expanded channels must not be interpreted as LOW.

## Evidence
Target build attempted again: blocked during reconfiguration because cmake is not on PATH. No compiler ran, no zero-warning claim can be made. No host test execution, flash, physical observation or three-node integration has taken place. Toolchain repair remains necessary for target build acceptance. No board absence is claimed.

## Pending test cases
Run actual portable source tests for NULL state, session zero normalization, pre-HELLO command, matching HELLO, duplicate/out-of-order seq, UINT32_MAX exhaustion, reconnect stale sessions, all-HIGH samples, stable LOW, intermittent LOW and masking unowned bits. Platform cases: invalid NVS blobs/commit failure, role mismatch, oversize/embedded-NUL/malformed frames, partial writes, reconnect, TWDT cleanup, debounce at 29/30/31 ms and uint32 millisecond wrap. All are unexecuted.
