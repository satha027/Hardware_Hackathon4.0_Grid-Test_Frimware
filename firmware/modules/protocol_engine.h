/* Session sequencing policy, independent of sockets and vendor SDKs. */
#ifndef PROTOCOL_ENGINE_H
#define PROTOCOL_ENGINE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct
{
    uint32_t session;
    uint32_t last_sequence;
    bool handshaken;
} protocol_engine_t;
/** @brief Resets borrowed session state for a new transport connection.
 * @param[out] engine Non-NULL destination; NULL is ignored.
 * @param[in] session Nonzero connection identifier; zero maps to one.
 */
void protocol_engine_begin(protocol_engine_t *engine, uint32_t session);
/** @brief Validates and consumes strictly increasing per-session sequences.
 * @param[in,out] engine Session state, borrowed during call.
 * @param[in] session Must equal current connection identifier.
 * @param[in] sequence Range 1..UINT32_MAX; reconnect before exhaustion.
 * @param[in] is_hello True only for HELLO handshake.
 * @return True if accepted; false for invalid, stale or unhandshaken requests.
 * @note Non-blocking. Consumed commands cannot be replayed, including NACKs.
 */
bool protocol_engine_accept(protocol_engine_t *engine, uint32_t session,
                            uint32_t sequence, bool is_hello);
#endif
