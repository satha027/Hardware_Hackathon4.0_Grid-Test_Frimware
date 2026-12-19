/* Serialized U2 expander interface. Caller holds probe-owner mutex. */
#ifndef PCF_PORT_H
#define PCF_PORT_H
#include <stdbool.h>
#include <stdint.h>
/** @brief Discover exactly one address per H1/H2/H3 and release all ports.
 * @return True if initialized; false on ambiguity/missing device/error. Task context only.
 */
bool pcf_port_init(void);
/** @brief Remove SDK bus ownership, emit nine open-drain SCL pulses and STOP,
 * rebuild device handles and attempt acknowledged release. Caller serializes access.
 * @return True if bus lines released and all expected devices initialized; false otherwise.
 * @note Recovery does not prove electrical HIGH at every connected needle.
 */
bool pcf_port_recover(void);
/** @brief Write all three output latches 0xFF; attempt every device even on error.
 * @return True if every release transaction was acknowledged. Not physical HIGH proof.
 */
bool pcf_port_release(void);
/** @brief Drive exactly one measured PCF port LOW after caller releases other owners.
 * @param[in] device H1..H3. @param[in] bit P0..P7 except unused P3.
 * @return True if write acknowledged and selected port reads LOW; false otherwise.
 */
bool pcf_port_drive(uint8_t device, uint8_t bit);
/** @brief Read all three actual electrical port values.
 * @param[out] values Borrowed three-byte destination, non-NULL.
 * @return True if all reads succeeded; false means no samples are valid.
 */
bool pcf_port_read(uint8_t values[3]);
#endif
