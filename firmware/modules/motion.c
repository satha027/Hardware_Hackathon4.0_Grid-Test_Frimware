/* Absolute target planner with stopping-distance control and no dynamic allocation. */
#include "motion.h"
#include <stddef.h>
#include <math.h>
#include <string.h>

/** @brief Abstract phase table, not a verified ULN2003 connector mapping. */
static const uint8_t phase_masks[8] = {1U,3U,2U,6U,4U,12U,8U,9U};

motion_status_t motion_init(motion_t *axis, uint32_t steps_per_rev, uint32_t acceleration,
                            int32_t minimum, int32_t maximum)
{
    if (axis == NULL) { return MOTION_INVALID; }
    memset(axis, 0, sizeof(*axis));
    axis->estop = true;
    if ((steps_per_rev == 0U) || (steps_per_rev > 1000000U) ||
        (acceleration == 0U) || (acceleration > 1000000U) ||
        (minimum < -1000000000) || (maximum > 1000000000) || (minimum >= maximum))
    { return MOTION_INVALID; }
    axis->half_steps_per_rev = steps_per_rev;
    axis->acceleration = acceleration;
    axis->minimum = minimum;
    axis->maximum = maximum;
    axis->rpm = 1U;
    axis->stride = 1U;
    axis->stopped = true;
    axis->estop = false;
    return MOTION_OK;
}

motion_status_t motion_target(motion_t *axis, int32_t target)
{
    if ((axis == NULL) || (axis->half_steps_per_rev == 0U)) { return MOTION_INVALID; }
    if (axis->estop) { return MOTION_ESTOP; }
    if (!axis->referenced) { return MOTION_UNREFERENCED; }
    int64_t distance = (int64_t)target - axis->position;
    if ((target < axis->minimum) || (target > axis->maximum) ||
        ((distance % axis->stride) != 0)) { return MOTION_INVALID; }
    double stop_distance = axis->velocity*axis->velocity/(2.0*(double)axis->acceleration) + axis->stride;
    double available = axis->velocity >= 0.0 ?
        (double)axis->maximum-axis->position : (double)axis->position-axis->minimum;
    if ((axis->velocity != 0.0) && (stop_distance > available)) { return MOTION_UNREACHABLE; }
    axis->target = target;
    return MOTION_OK;
}

motion_status_t motion_settings(motion_t *axis, uint8_t rpm, bool full_step, bool invert)
{
    if ((axis == NULL) || (rpm < 1U) || (rpm > 20U) || (axis->half_steps_per_rev == 0U)) { return MOTION_INVALID; }
    if (axis->estop) { return MOTION_ESTOP; }
    if (!axis->stopped || (axis->target != axis->position)) { return MOTION_BUSY; }
    axis->rpm = rpm;
    axis->stride = full_step ? 2U : 1U;
    axis->invert = invert;
    /* Full stepping uses two energized abstract phases, retaining commanded position. */
    if (full_step && ((axis->phase & 1U) == 0U)) { axis->phase = (uint8_t)((axis->phase+1U)&7U); }
    return MOTION_OK;
}

motion_status_t motion_reference(motion_t *axis, int32_t position)
{
    if ((axis == NULL) || (axis->half_steps_per_rev == 0U) ||
        (position < axis->minimum) || (position > axis->maximum)) { return MOTION_INVALID; }
    if (axis->estop) { return MOTION_ESTOP; }
    if (!axis->stopped || (axis->target != axis->position)) { return MOTION_BUSY; }
    axis->position = position;
    axis->target = position;
    axis->phase_fraction = 0.0;
    axis->referenced = true;
    return MOTION_OK;
}

void motion_estop(motion_t *axis)
{
    if (axis != NULL)
    {
        axis->estop = true;
        axis->referenced = false;
        axis->velocity = 0.0;
        axis->phase_fraction = 0.0;
        axis->target = axis->position;
        axis->stopped = true;
    }
}

motion_status_t motion_tick(motion_t *axis, uint32_t now_us, uint8_t *coil_mask)
{
    if (coil_mask == NULL) { return MOTION_INVALID; }
    *coil_mask = 0U;
    if ((axis == NULL) || (axis->half_steps_per_rev == 0U)) { return MOTION_INVALID; }
    uint32_t elapsed_us = now_us-axis->last_us;
    axis->last_us = now_us;
    if (axis->estop) { return MOTION_ESTOP; }
    if (elapsed_us > 100000U) { motion_estop(axis); return MOTION_CLOCK_FAULT; }
    if (!axis->referenced) { return MOTION_UNREFERENCED; }
    int64_t distance = (int64_t)axis->target-axis->position;
    if ((distance == 0) && (axis->velocity == 0.0))
    { axis->stopped = true; axis->phase_fraction = 0.0; return MOTION_OK; }
    double dt = (double)elapsed_us/1000000.0;
    double desired = distance > 0 ? 1.0 : (distance < 0 ? -1.0 : 0.0);
    double speed_limit = (double)axis->half_steps_per_rev*(double)axis->rpm/60.0;
    double brake_speed = sqrt(2.0*(double)axis->acceleration*fabs((double)distance));
    double requested = desired*fmin(speed_limit, brake_speed);
    double change = (double)axis->acceleration*dt;
    double old_velocity = axis->velocity;
    if (requested > axis->velocity) { axis->velocity = fmin(requested, axis->velocity+change); }
    else { axis->velocity = fmax(requested, axis->velocity-change); }
    axis->phase_fraction += (old_velocity+axis->velocity)*0.5*dt;
    axis->stopped = false;
    if (fabs(axis->phase_fraction) >= (double)axis->stride)
    {
        if (fabs(axis->phase_fraction) >= 2.0*(double)axis->stride)
        { motion_estop(axis); return MOTION_CLOCK_FAULT; }
        int direction = axis->phase_fraction > 0.0 ? 1 : -1;
        int64_t next = (int64_t)axis->position + direction*(int)axis->stride;
        if ((next < axis->minimum) || (next > axis->maximum))
        { motion_estop(axis); return MOTION_UNREACHABLE; }
        axis->position = (int32_t)next;
        axis->phase_fraction -= (double)(direction*(int)axis->stride);
        int electrical = axis->invert ? -direction : direction;
        axis->phase = (uint8_t)(((int)axis->phase + electrical*(int)axis->stride+8)&7);
        if ((axis->position == axis->target) && (old_velocity*desired >= 0.0))
        { axis->velocity = 0.0; axis->phase_fraction = 0.0; axis->stopped = true; }
    }
    if (!axis->stopped) { *coil_mask = phase_masks[axis->phase]; }
    return MOTION_OK;
}
