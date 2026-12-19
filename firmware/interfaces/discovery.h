/* Read-only commissioning discovery; discovery alone is not authentication. */
#ifndef DISCOVERY_H
#define DISCOVERY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/** @brief Broadcasts nonce challenge and accepts matching GridTest v1 server offer.
 * @param[out] ipv4 Borrowed dotted-IPv4 destination, at least 16 bytes.
 * @param[in] capacity Destination capacity in bytes.
 * @param[out] port Borrowed TCP-port destination, non-NULL.
 * @return True for a syntactically valid nonce-matched offer; false on timeout/error.
 * @note Blocks at most approximately one second; not authenticated. Active and
 * privileged operations must remain inhibited until pairing is implemented.
 */
bool discovery_find(char *ipv4, size_t capacity, uint16_t *port);
#endif
