#include <cmath>
#include <memory>

#include "audio_toolbox/processors/delay/fractional_delay.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

const uint32_t SAMPLE_RATE = 44100;
const real_type DELAY = 10.0f;
const uint32_t NUM_SAMPLES = 256;

/** @brief LFO with a constant output, so the modulation offset is fixed. */
std::unique_ptr<WavetableOscillator> make_constant_lfo(real_type value)
{
    LookupTable lut([value](float) { return value; }, 0.0f, 2.0f * M_PI, 64);
    return std::make_unique<WavetableOscillator>(std::move(lut), SAMPLE_RATE, 1.0f);
}

std::unique_ptr<WavetableOscillator> make_sine_lfo(real_type frequency)
{
    LookupTable lut([](float x) { return std::sin(x); }, 0.0f, 2.0f * M_PI, 1024);
    return std::make_unique<WavetableOscillator>(std::move(lut), SAMPLE_RATE, frequency);
}

} // namespace

TEST(FractionalDelayModulationTest, LargeNegativeModulationStaysInRange)
{
    FractionalDelay delay{ DELAY, make_constant_lfo(-1.0f) };
    delay.set_modulation_depth(1e6f);

    for (uint32_t n = 0; n < NUM_SAMPLES; ++n)
    {
        real_type input = (n % 2 == 0) ? 1.0f : -1.0f;
        real_type output = delay.process_mono_sample(input);
        ASSERT_TRUE(std::isfinite(output)) << "n = " << n;
        ASSERT_LE(std::abs(output), 1.0f) << "n = " << n;
    }
}

TEST(FractionalDelayModulationTest, LargePositiveModulationClampsToMaxDelay)
{
    FractionalDelay delay{ DELAY, make_constant_lfo(1.0f) };
    delay.set_modulation_depth(1e3f);

    // With a ramp input the output lags the input by the effective delay.
    // The delay line holds up to floor(DELAY) + 1 samples, so a clamped read
    // lags by that (give or take the one-sample indexing offset of the
    // circular buffer), while a wrapped read would lag by much less.
    const real_type max_delay = std::floor(DELAY) + 1.0f;
    for (uint32_t n = 0; n < NUM_SAMPLES; ++n)
    {
        real_type output = delay.process_mono_sample(static_cast<real_type>(n));
        ASSERT_TRUE(std::isfinite(output)) << "n = " << n;
        if (n > 2 * max_delay)
        {
            real_type lag = static_cast<real_type>(n) - output;
            ASSERT_GE(lag, max_delay - 1.0f) << "n = " << n;
            ASSERT_LE(lag, max_delay) << "n = " << n;
        }
    }
}

TEST(FractionalDelayModulationTest, DeepSineModulationStaysBounded)
{
    FractionalDelay delay{ DELAY, make_sine_lfo(500.0f) };
    delay.set_modulation_depth(100.0f * DELAY);

    for (uint32_t n = 0; n < 4 * NUM_SAMPLES; ++n)
    {
        real_type input = std::sin(0.1f * static_cast<real_type>(n));
        real_type output = delay.process_mono_sample(input);
        ASSERT_TRUE(std::isfinite(output)) << "n = " << n;
        ASSERT_LE(std::abs(output), 1.0f) << "n = " << n;
    }
}

TEST(FractionalDelayModulationTest, NoLfoIsSafe)
{
    FractionalDelay delay{ DELAY };
    EXPECT_EQ(delay.get_lfo(), nullptr);
    EXPECT_EQ(delay.get_modulation_frequency(), 0.0f);
    delay.set_modulation_frequency(1.0f);
    delay.randomize();
    real_type output = delay.process_mono_sample(1.0f);
    EXPECT_TRUE(std::isfinite(output));
}

TEST(FractionalDelayModulationTest, GetLfoReturnsOwnedLfo)
{
    FractionalDelay delay{ DELAY, make_sine_lfo(1.0f) };
    ASSERT_NE(delay.get_lfo(), nullptr);
    EXPECT_FLOAT_EQ(delay.get_lfo()->get_frequency(), 1.0f);
}
