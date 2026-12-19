/* Portable session/replay policy; single protocol-owner task mutates state. */
#include "protocol_engine.h"
#include <stddef.h>
void protocol_engine_begin(protocol_engine_t *engine, uint32_t session)
{
    if (engine != NULL)
    {
        engine->session = session == 0U ? 1U : session;
        engine->last_sequence = 0U;
        engine->handshaken = false;
    }
}
bool protocol_engine_accept(protocol_engine_t *engine, uint32_t session,
                            uint32_t sequence, bool is_hello)
{
    if ((engine == NULL) || (session != engine->session) ||
        (sequence == 0U) || (sequence <= engine->last_sequence) ||
        (!engine->handshaken && !is_hello))
    {
        return false;
    }
    engine->last_sequence = sequence;
    if (is_hello) { engine->handshaken = true; }
    return true;
}
