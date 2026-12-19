/* Idle-probe sample classification; no electrical fault attribution is implied. */
#ifndef SELF_TEST_H
#define SELF_TEST_H
#include <stdint.h>
typedef struct
{
    uint64_t stuck_low;
    uint64_t intermittent;
} self_test_result_t;
/** @brief Classifies repeated, released-input measurements against expected HIGH.
 * @param[in] owned Bitmask of channels included in every sample.
 * @param[in] all_high Bitwise AND of all sampled HIGH masks.
 * @param[in] any_high Bitwise OR of all sampled HIGH masks.
 * @return Masks of always LOW and intermittently LOW channels.
 * @pre Caller collected at least two actual GPIO samples with probes released.
 * @note Non-blocking; LOW may be a connected load, not a defective MCU.
 */
self_test_result_t self_test_classify(uint64_t owned, uint64_t all_high, uint64_t any_high);
#endif
