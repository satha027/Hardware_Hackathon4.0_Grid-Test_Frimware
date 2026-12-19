/* Portable absolute-target motion planner. Caller serializes all access.
 * Canonical positions are half-step phase transitions, independent of drive mode.
 * This planner has no GPIO access; wiring/calibration gates belong to the adapter.
 */
#ifndef MOTION_H
#define MOTION_H
#include <stdbool.h>
#include <stdint.h>
/** @brief Motion operation result; no value implies physical movement occurred. */
typedef enum
{
    MOTION_OK = 0, MOTION_INVALID, MOTION_UNREFERENCED, MOTION_BUSY,
    MOTION_ESTOP, MOTION_UNREACHABLE, MOTION_CLOCK_FAULT
} motion_status_t;
/** @brief Single-owner planner state; position is commanded, never encoder feedback. */
typedef struct
{
    int32_t position;
    int32_t target;
    int32_t minimum;
    int32_t maximum;
    uint32_t half_steps_per_rev;
    uint32_t acceleration;
    uint32_t last_us;
    double velocity;
    double phase_fraction;
    uint8_t rpm;
    uint8_t stride;
    uint8_t phase;
    bool invert;
    bool referenced;
    bool stopped;
    bool estop;
} motion_t;
/** @brief Initializes planner with unknown physical reference and de-energized state.
 * @param[out] axis Non-NULL borrowed state, ignored if NULL.
 * @param[in] steps_per_rev Verified half-step transitions per output revolution; zero invalid.
 * @param[in] acceleration Half-step units/s^2, range 1..1000000.
 * @param[in] minimum Lower canonical position, range -1000000000..1000000000.
 * @param[in] maximum Upper position, strictly greater than minimum, same range.
 * @return OK if configured, INVALID otherwise; no physical outputs.
 */
motion_status_t motion_init(motion_t *axis, uint32_t steps_per_rev, uint32_t acceleration,
                            int32_t minimum, int32_t maximum);
/** @brief Replaces absolute target without queuing deltas or resetting velocity.
 * @param[in,out] axis Borrowed initialized state.
 * @param[in] target Canonical half-step position within limits; full mode requires even offset.
 * @return OK, INVALID, UNREFERENCED, ESTOP or UNREACHABLE if braking violates soft limits.
 */
motion_status_t motion_target(motion_t *axis, int32_t target);
/** @brief Sets RPM, full/half mode and inversion only while stopped.
 * @param[in,out] axis Borrowed initialized state.
 * @param[in] rpm Output revolutions/minute, 1..20.
 * @param[in] full_step True advances two canonical units per phase output.
 * @param[in] invert Reverses electrical phase direction, not position sign.
 * @return OK, INVALID, BUSY or ESTOP; nonblocking and no output.
 */
motion_status_t motion_settings(motion_t *axis, uint8_t rpm, bool full_step, bool invert);
/** @brief Explicitly assigns a stopped position without emitting motor steps.
 * @param[in,out] axis Borrowed initialized state.
 * @param[in] position Canonical coordinate within limits.
 * @return OK, INVALID, BUSY or ESTOP. Caller must establish physical reference separately.
 */
motion_status_t motion_reference(motion_t *axis, int32_t position);
/** @brief Advances bounded motion by explicit uint32 microsecond time.
 * @param[in,out] axis Borrowed serialized state.
 * @param[in] now_us Wrapping 32-bit microsecond clock; call interval <=100000 us.
 * @param[out] coil_mask Borrowed output; zero means de-energize; low four bits are abstract phases.
 * @return OK, ESTOP, INVALID or CLOCK_FAULT. At most one phase transition per call;
 * overload latches stop rather than issuing a burst of catch-up steps.
 * @note Concrete coil order must be validated separately. Not a hardware cutoff.
 */
motion_status_t motion_tick(motion_t *axis, uint32_t now_us, uint8_t *coil_mask);
/** @brief Latches stop, invalidates reference and requests coil power OFF immediately.
 * @param[in,out] axis Borrowed state, NULL ignored. Adapter must cut outputs itself.
 */
void motion_estop(motion_t *axis);
#endif
