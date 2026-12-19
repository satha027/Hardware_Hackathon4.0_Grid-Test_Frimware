# Implemented GridTest protocol (commissioning version 1)

This documents implemented commands only. It is not the full requested production protocol. No active motion or probe driving is authorized. Plaintext discovery/TCP are unauthenticated and confined to an isolated lab LAN. Never expose ports to an untrusted network.

## Connection and framing
UDP/8766 receives `GRIDTEST_DISCOVER 1 <8 lowercase hex nonce>` and responds `GRIDTEST_OFFER 1 <same nonce> <TCP port>`. Firmware derives the IPv4 address from the reply source, not a hardcoded laptop address. Offers are nonce matched but not authenticated, paired or resistant to an on-LAN attacker. Discovery required by default; timeout retries with bounded exponential delay. TCP defaults to port 8765.

Node first emits `{"type":"SESSION","session":123}`, then HELLO with role/owned mask and READ_ONLY capabilities. A session ID is a random nonzero uint32, not an authentication secret. Server sends:
```json
{"cmd":"HELLO","session":123,"seq":1}
```
All requests are JSON objects, newline terminated. Fields: cmd string (case-sensitive), session integer 1..4294967295 matching advertised ID, seq integer in same range strictly greater than last consumed seq. Reconnect before exhaustion. Duplicate seq is rejected, not reexecuted or cached. Invalid commands with valid envelopes consume sequence. Root duplicate keys are rejected. Unicode escapes are rejected (including escaped NUL); raw UTF-8 credentials are not presently accepted by an implemented update command. Depth <=4, maximum 2047 frame bytes excluding newline. CRLF accepted by JSON whitespace handling. Embedded literal NUL, frame overflow or send failure closes connection. Incomplete frame deadline 2 s; no new accepted sequence for 6 s closes connection.

Server should send PING every 2 s and require PONG. Node has an accepted-command idle deadline rather than independent outbound heartbeat. It does not yet implement the requested heartbeat sequence/missed-PONG state machine. CLI logs may not be substituted for network acknowledgments.

## Commands
All commands below use the envelope above; no extra fields are currently used. Extra unknown fields are not rejected (remaining schema limitation).

|cmd|Implemented result|Restrictions|
|--|--|--|
|HELLO|CAPS|Required before any other command|
|GET_CAPS|CAPS, board_id, drive_enabled=false, expander=false, servo=false, hardware_cutoff_verified=false|No physical readiness asserted|
|PING|PONG|Roundtrip can be timed by server, not physical actuation latency|
|READ_ALL|board_id, timestamp_us, levels, valid, pins|Sequential direct input reads only|
|SELF_TEST|status PASS/FAIL/SKIP, stuck_low and intermittent masks|Three released-input samples 10 ms apart; expected HIGH; attached DUT can cause FAIL|
|RELEASE|direct_released bool, expander_release UNKNOWN|Releases all direct probes; pin-specific release not implemented|
|RELEASE_ALL|Same as RELEASE|Does not establish disconnected expander release|
|estop|ACK/NACK, direct_released, motors_enabled=false, physical_cutoff_verified=false|Does not claim physical motor stop measurement|
|move,set_pos,set_dir,set_mode,set_rpm|NACK MOTOR_WIRING_AND_CALIBRATION_UNSET|No physical output, no success simulation|
|REBOOT|NACK, direct_released=false|Network reboot inhibited until authentication exists; use local USB reboot|
|DRIVE_LOW,SET_RESULT,set_moving,set_wifi,OTA and other names|NACK COMMISSIONING_READ_ONLY|Not implemented; do not interpret as successful setup|

Response envelope:
```json
{"session":123,"seq":2,"latency_us":100,"response":{"type":"PONG"}}
```
latency_us measures parser/handler processing from entry for the complete received line, excluding socket-send time; local timestamp_us is esp_timer monotonic microseconds since boot. Times from different boards are not synchronized. Parser/envelope errors may be uncorrelated: INVALID_JSON, FRAME_INVALID, DUPLICATE_KEY, SESSION_OR_SEQUENCE. Normal command results are not yet a uniform ACK/NACK schema.

READ_ALL example payload:
```json
{"type":"READ_ALL","board_id":1,"timestamp_us":123456,"levels":"0000000000001c7f","valid":"0000000000001c7f","pins":[{"pin":1,"gpio":8,"high":true}]}
```
Illustrative abbreviated pins array; actual response contains every direct channel. `pin` is global logical channel, not GPIO. Hex masks always 16 lowercase hex digits; bit zero is channel 1, bit 63 channel 64. A zero validity bit means unavailable, not LOW. `valid` means sampled configured direct input, not independent electrical qualification.

U1 emits LID_EVENT with switch1_closed/switch2_closed booleans after stable 30 ms. Existing implementation debounces combined switch state, not independently, and sampling is blocked during network operations: NOT a suitable motor interlock.

## Local USB CLI
Native USB Serial/JTAG only; terminal may select 115200 but this is not UART baud timing. Implemented: help, status, get_nvs (credentials redacted), reset_nvs (confirmation instructions), reset_nvs CONFIRM (application namespace only), reboot. Other requested tests and motion commands explicitly report UNSUPPORTED_OR_UNCOMMISSIONED, not PASS. CLI is not an alternative automatic hardware qualification.
