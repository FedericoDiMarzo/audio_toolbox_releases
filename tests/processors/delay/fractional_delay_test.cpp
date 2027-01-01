#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

#include "audio_toolbox/processors/delay/fractional_delay.hpp"

#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr real_type DELAY = 10.0f;
constexpr uint32_t NUM_SAMPLES = 32;

/** Feeds an impulse and returns the index of the output peak. */
uint32_t impulse_peak_index(FractionalDelay& fd)
{
    std::array<real_type, NUM_SAMPLES> out{};
    for (uint32_t i = 0; i < NUM_SAMPLES; ++i)
    {
        out[i] = fd.process_mono_sample(i == 0 ? 1.0f : 0.0f);
    }
    auto it =
        std::max_element(out.begin(), out.end(), [](real_type a, real_type b) { return std::abs(a) < std::abs(b); });
    return static_cast<uint32_t>(std::distance(out.begin(), it));
}

} // namespace

// The constructor used to clip the delay against a range that was not yet
// initialized, so the requested delay was not applied.
TEST(FractionalDelayTest, ConstructorAppliesDelay)
{
    FractionalDelay fd(DELAY);
    EXPECT_NEAR(static_cast<real_type>(impulse_peak_index(fd)), DELAY, 1.0f);
}
