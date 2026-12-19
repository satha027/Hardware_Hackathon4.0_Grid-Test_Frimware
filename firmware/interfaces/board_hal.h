/* All local direct/expander probe access is serialized by platform mutex. */
#ifndef BOARD_HAL_H
#define BOARD_HAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/** @brief Actual electrical sample; gpio contains P-bit for expander samples. */
typedef struct { uint8_t channel; uint8_t gpio; bool high; } board_hal_sample_t;
/** @brief Initialize role inputs, U2 expanders and independent software lease worker.
 * @return True on complete initialization; false leaves scanning unavailable.
 * @pre Call once before other APIs in task context.
 */
bool board_hal_init(void);
/** @brief Release all local latches; failed I2C release blocks further drives.
 * @return True on acknowledged release, not proof that connected nets read HIGH.
 */
bool board_hal_release_all(void);
/** @brief Activate one owned global channel for non-renewable 80 ms software lease.
 * @param[in] pin Global row-major channel 1..64.
 * @return True if selected and readback LOW, false on invalid/fault/busy owner.
 * @note No independent physical cutoff; CPU/bus stalls can delay release.
 */
bool board_hal_drive(uint8_t pin);
/** @brief Snapshot actual local states and validity; zero means sample failure.
 * @param[out] samples Borrowed storage. @param[in] capacity At least 37 entries on U2.
 * @param[out] levels HIGH mask. @param[out] valid Readable channel mask.
 * @return Number sampled, zero on error. Blocking bounded mutex/I2C calls.
 */
size_t board_hal_read(board_hal_sample_t *samples,size_t capacity,uint64_t *levels,uint64_t *valid);
/** @brief Query local active channel, zero when released; negative means fault.
 * @return Channel or zero, -1 on failed lock/fault. Task-context only.
 */
int board_hal_active(void);
/** @brief Read both active-low U1 lid inputs; other roles return false.
 * @return True only for U1 with both raw switch inputs LOW; no debounce qualification.
 * @note Used for immediate opening response, not an independent hardware interlock.
 */
bool board_hal_lid_closed(void);
#endif
