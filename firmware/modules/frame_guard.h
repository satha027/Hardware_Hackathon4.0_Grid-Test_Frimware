/* Bounded JSON envelope lexical validation before allocating a parser tree. */
#ifndef FRAME_GUARD_H
#define FRAME_GUARD_H
#include <stdbool.h>
#include <stddef.h>
/** @brief Rejects oversized, deeply nested or dangerous JSON string encodings.
 * @param[in] frame Borrowed byte buffer, not retained; NULL invalid.
 * @param[in] length Exact bytes, excluding terminator; 1..2047.
 * @return True if nesting/string lexical constraints hold, not full JSON validity.
 * @note Parser must still validate syntax and unique object keys. This guard
 * rejects all escaped Unicode to exclude embedded NUL/ambiguous command strings.
 */
bool frame_guard_check(const char *frame, size_t length);
#endif
