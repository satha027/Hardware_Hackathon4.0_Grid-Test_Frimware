/* Runtime network configuration; no vendor types cross this boundary. */
#ifndef RUNTIME_CONFIG_H
#define RUNTIME_CONFIG_H
#include <stdbool.h>
#include <stdint.h>
typedef struct
{
    char ssid[33];
    char password[65];
    char server_ip[16];
    uint16_t server_port;
    uint8_t board_id;
} runtime_config_t;
/** @brief Loads validated complete configuration or compile-time defaults.
 * @param[out] config Non-NULL borrowed destination.
 * @return True on success; false on storage error or invalid persisted data.
 * @pre NVS is initialized. Blocking task-context operation.
 */
bool runtime_config_load(runtime_config_t *config);
/** @brief Atomically saves one validated configuration blob; takes effect on reboot.
 * @param[in] config Non-NULL borrowed input, not retained.
 * @return True after successful NVS commit; false on invalid data or storage error.
 * @pre NVS initialized; call only while all probes are released.
 * @note Blocking; credentials are plaintext unless NVS encryption is configured.
 */
bool runtime_config_save(const runtime_config_t *config);
#endif
