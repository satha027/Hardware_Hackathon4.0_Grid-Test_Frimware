/* Classifies measured idle states against the pull-up expectation. */
#include "self_test.h"
self_test_result_t self_test_classify(uint64_t owned, uint64_t all_high, uint64_t any_high)
{
    self_test_result_t result = {
        .stuck_low = owned & ~any_high,
        .intermittent = owned & any_high & ~all_high
    };
    return result;
}
