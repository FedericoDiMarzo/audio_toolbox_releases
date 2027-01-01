#include "audio_toolbox/processors/delay/fractional_delay.hpp"
#include "audio_toolbox/processors/delay/integer_delay.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t MAX_DELAY = 16;
constexpr uint32_t NUM_SAMPLES = 64;

// Input is a ramp 1, 2, 3, ... so every sample is distinct and non-zero.
real_type input_at(uint32_t n)
{
    return static_cast<real_type>(n + 1);
}

// Expected output of a delay of `delay` samples: the input shifted by exactly `delay`, zeros before.
real_type expected_at(uint32_t n, uint32_t delay)
{
    return n >= delay ? input_at(n - delay) : 0.0f;
}

} // namespace

class DelayAlignmentTest : public ::testing::TestWithParam<uint32_t>
{
};

TEST_P(DelayAlignmentTest, IntegerDelayShiftsByExactlyN)
{
    const uint32_t delay = GetParam();
    IntegerDelay delay_line(MAX_DELAY);
    delay_line.set_delay(delay);
    ASSERT_EQ(delay_line.get_delay(), delay);

    for (uint32_t n = 0; n < NUM_SAMPLES; n++)
    {
        EXPECT_NEAR(delay_line.process_mono_sample(input_at(n)), expected_at(n, delay), 1e-6)
            << "delay = " << delay << ", n = " << n;
    }
}

TEST_P(DelayAlignmentTest, FractionalDelayAtIntegerDelayShiftsByExactlyN)
{
    const uint32_t delay = GetParam();
    FractionalDelay delay_line(static_cast<real_type>(delay));

    for (uint32_t n = 0; n < NUM_SAMPLES; n++)
    {
        EXPECT_NEAR(delay_line.process_mono_sample(input_at(n)), expected_at(n, delay), 1e-6)
            << "delay = " << delay << ", n = " << n;
    }
}

INSTANTIATE_TEST_SUITE_P(IntegerDelays, DelayAlignmentTest, ::testing::Values(0u, 1u, 2u, 3u, 7u, 8u, 15u, 16u));
