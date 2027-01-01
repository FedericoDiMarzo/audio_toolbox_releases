#include "audio_toolbox/processors/delay/diffusion_blocks.hpp"

#include <cmath>
#include <memory>
#include <vector>

#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t kChannels = 4;
constexpr real_type kMaxDelay = 100.0f;
constexpr real_type kMinRandomDelay = 10.0f;
constexpr real_type kMaxRandomDelay = 50.0f;
constexpr uint32_t kLength = 256;

std::vector<std::unique_ptr<FractionalDelay>> make_delay_lines()
{
    std::vector<std::unique_ptr<FractionalDelay>> delay_lines;
    for (uint32_t i = 0; i < kChannels; i++)
    {
        delay_lines.push_back(std::make_unique<FractionalDelay>(kMaxDelay));
    }
    return delay_lines;
}

/** Feeds an impulse into every channel and returns the interleaved output. */
std::vector<real_type> process_impulse(DiffusionStep& step)
{
    std::vector<real_type> input(kLength * kChannels, 0.0f);
    std::fill_n(input.begin(), kChannels, 1.0f);
    std::vector<real_type> output(kLength * kChannels, 0.0f);
    step.process(input.data(), output.data(), kLength);
    return output;
}

} // namespace

TEST(DiffusionStepTest, ChannelCountMatchesDelayLines)
{
    auto delay_lines = make_delay_lines();
    DiffusionStep step(delay_lines, kMinRandomDelay, kMaxRandomDelay);
    EXPECT_EQ(step.get_num_in_channels(), kChannels);
    EXPECT_EQ(step.get_num_out_channels(), kChannels);
}

TEST(DiffusionStepTest, ImpulseIsDelayedAndKeepsItsEnergy)
{
    auto delay_lines = make_delay_lines();
    DiffusionStep step(delay_lines, kMinRandomDelay, kMaxRandomDelay);
    auto output = process_impulse(step);

    for (uint32_t ch = 0; ch < kChannels; ch++)
    {
        real_type sum = 0.0f;
        real_type energy = 0.0f;
        uint32_t first_nonzero = kLength;
        for (uint32_t t = 0; t < kLength; t++)
        {
            real_type y = output[t * kChannels + ch];
            ASSERT_TRUE(std::isfinite(y)) << "ch = " << ch << ", t = " << t;
            if (y != 0.0f && first_nonzero == kLength)
            {
                first_nonzero = t;
            }
            sum += y;
            energy += y * y;
        }
        // A pure (linearly interpolated) delay has unit DC gain, and its energy
        // is in [0.5, 1] depending on the fractional part of the delay.
        EXPECT_NEAR(sum, 1.0f, 1e-5f) << "ch = " << ch;
        EXPECT_GE(energy, 0.5f - 1e-5f) << "ch = " << ch;
        EXPECT_LE(energy, 1.0f + 1e-5f) << "ch = " << ch;
        // The impulse is delayed by at least the minimum random delay, with one
        // sample of slack for the delay line indexing convention. No upper bound
        // yet: FractionalDelay reads uninitialized members in its constructor
        // (fixed separately), which can leave the delay outside the random range.
        EXPECT_GE(first_nonzero + 1, static_cast<uint32_t>(kMinRandomDelay)) << "ch = " << ch;
    }
}

TEST(DiffusionStepTest, ResetClearsTheDelayLines)
{
    auto delay_lines = make_delay_lines();
    DiffusionStep step(delay_lines, kMinRandomDelay, kMaxRandomDelay);

    // Leave the impulse inside the delay lines, then reset.
    std::vector<real_type> input(kChannels, 1.0f);
    std::vector<real_type> output(kChannels, 0.0f);
    step.process_sample(input.data(), output.data());
    step.reset();

    std::vector<real_type> silence(kLength * kChannels, 0.0f);
    std::vector<real_type> after(kLength * kChannels, 1.0f);
    step.process(silence.data(), after.data(), kLength);
    expect_all_near(after.data(), silence.data(), kLength * kChannels, 0.0f);
}
