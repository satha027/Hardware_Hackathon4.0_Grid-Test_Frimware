/* Host assertions execute actual firmware policy sources, not reimplemented models. */
#include "motion.h"
#include "frame_guard.h"
#include <string.h>
#include "protocol_engine.h"
#include "self_test.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

/** @brief Exercises session/replay boundaries including exhaustion and reconnect. */
static void test_sessions(void)
{
    protocol_engine_t protocol;
    protocol_engine_begin(&protocol, 7U);
    assert(!protocol_engine_accept(&protocol, 7U, 1U, false));
    assert(protocol_engine_accept(&protocol, 7U, 1U, true));
    assert(!protocol_engine_accept(&protocol, 7U, 1U, true));
    assert(!protocol_engine_accept(&protocol, 8U, 2U, false));
    assert(protocol_engine_accept(&protocol, 7U, UINT32_MAX, false));
    assert(!protocol_engine_accept(&protocol, 7U, 1U, false));
    protocol_engine_begin(&protocol, 8U);
    assert(!protocol_engine_accept(&protocol, 7U, 2U, true));
}

/** @brief Verifies LOW classification at high mask bits and outside owned channels. */
static void test_masks(void)
{
    uint64_t owned = UINT64_C(1) | (UINT64_C(1)<<63U);
    self_test_result_t result = self_test_classify(owned, 0U, UINT64_C(1));
    assert(result.stuck_low == (UINT64_C(1)<<63U));
    assert(result.intermittent == UINT64_C(1));
    result = self_test_classify(owned, UINT64_MAX, UINT64_MAX);
    assert(result.stuck_low == 0U && result.intermittent == 0U);
}

/** @brief Tests absolute replacement, no-motion reference, limits, modes and e-stop. */
static void test_motion(void)
{
    motion_t axis;
    uint8_t mask = 255U;
    assert(motion_init(&axis, 0U, 100U, -1000, 1000) == MOTION_INVALID);
    /* Synthetic calibration is test input only, never a hardware default. */
    assert(motion_init(&axis, 400U, 100U, -1000, 1000) == MOTION_OK);
    assert(motion_target(&axis, 100) == MOTION_UNREFERENCED);
    assert(motion_reference(&axis, 0) == MOTION_OK);
    assert(motion_settings(&axis, 20U, false, false) == MOTION_OK);
    assert(motion_target(&axis, 1001) == MOTION_INVALID);
    assert(motion_target(&axis, 100) == MOTION_OK);
    for (uint32_t now = 1000U; now <= 400000U; now += 1000U)
    { assert(motion_tick(&axis, now, &mask) == MOTION_OK); }
    assert(axis.position > 0);
    assert(motion_target(&axis, -50) == MOTION_OK);
    assert(axis.target == -50);
    for (uint32_t now = 401000U; now <= 10000000U; now += 1000U)
    { assert(motion_tick(&axis, now, &mask) == MOTION_OK); }
    assert(axis.position == -50 && axis.stopped);
    assert(motion_reference(&axis, 0) == MOTION_OK);
    assert(motion_settings(&axis, 1U, true, true) == MOTION_OK);
    assert(motion_target(&axis, 1) == MOTION_INVALID);
    assert(motion_target(&axis, 2) == MOTION_OK);
    motion_estop(&axis);
    assert(motion_tick(&axis, 10001000U, &mask) == MOTION_ESTOP);
    assert(mask == 0U && !axis.referenced);
    assert(motion_target(&axis, 0) == MOTION_ESTOP);
    assert(motion_init(&axis, 400U, 100U, -1000, 1000) == MOTION_OK);
    assert(motion_reference(&axis, 0) == MOTION_OK);
    axis.last_us = UINT32_MAX-499U;
    assert(motion_tick(&axis, 500U, &mask) == MOTION_OK);
    assert(motion_tick(&axis, 200000U, &mask) == MOTION_CLOCK_FAULT);
    assert(mask == 0U);
}

/** @brief Runs deterministic source-level behavior assertions on a host. */
int main(void)
{
    assert(frame_guard_check("{\"cmd\":\"PING\"}", strlen("{\"cmd\":\"PING\"}")));
    assert(!frame_guard_check("[[[[[]]]]]", 10U));
    assert(!frame_guard_check("{\"cmd\":\"PING\\u0000bad\"}", strlen("{\"cmd\":\"PING\\u0000bad\"}")));
    test_sessions();
    test_masks();
    test_motion();
    puts("portable cases passed");
    return 0;
}
