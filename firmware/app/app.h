/* Vendor-neutral GridTest application entry contract. */
#ifndef APP_H
#define APP_H
/** @brief Starts the read-only GridTest role selected by APP_BOARD_ID.
 * @pre Called once by the ESP-IDF entry adapter in task context.
 * @note Starts the platform worker and returns; task creation failure is logged.
 */
void app_start(void);
#endif
