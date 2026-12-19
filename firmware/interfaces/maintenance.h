/* Local USB maintenance startup; no UART0 ownership. */
#ifndef MAINTENANCE_H
#define MAINTENANCE_H
#include <stdbool.h>
/** @brief Starts bounded USB Serial/JTAG maintenance after NVS initialization.
 * @return True if USB driver and task are available; false on initialization error.
 * @pre Called once with all active outputs inhibited and NVS initialized.
 * @note Task owns its NVS handle; credentials are never echoed.
 */
bool maintenance_start(void);
#endif
