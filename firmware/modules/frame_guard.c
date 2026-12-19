/* Allocation-free JSON preflight: bounded nesting, no literal controls or Unicode escapes. */
#include "frame_guard.h"
#include <stdint.h>
bool frame_guard_check(const char *frame, size_t length)
{
    if ((frame == NULL) || (length == 0U) || (length > 2047U)) { return false; }
    char nesting[4];
    size_t depth = 0U;
    bool in_string = false;
    bool escape = false;
    for (size_t i = 0U; i < length; ++i)
    {
        uint8_t byte = (uint8_t)frame[i];
        if (byte == 0U) { return false; }
        if (in_string)
        {
            if (byte < 32U) { return false; }
            if (escape)
            {
                if (byte == (uint8_t)'u') { return false; }
                escape = false;
            }
            else if (byte == (uint8_t)'\\') { escape = true; }
            else if (byte == (uint8_t)'"') { in_string = false; }
        }
        else if (byte == (uint8_t)'"') { in_string = true; }
        else if ((byte == (uint8_t)'{') || (byte == (uint8_t)'['))
        {
            if (depth == sizeof(nesting)) { return false; }
            nesting[depth++] = (char)byte;
        }
        else if ((byte == (uint8_t)'}') || (byte == (uint8_t)']'))
        {
            if (depth == 0U) { return false; }
            char expected = byte == (uint8_t)'}' ? '{' : '[';
            --depth;
            if (nesting[depth] != expected) { return false; }
        }
    }
    return !in_string && !escape && (depth == 0U);
}
