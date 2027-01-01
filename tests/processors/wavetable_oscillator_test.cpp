#include <cmath>

#include "audio_toolbox/math/lookup_table.hpp"
#include "audio_toolbox/math/random.hpp"
#include "audio_toolbox/processors/oscillators/wavetable_oscillator.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{
constexpr uint32_t sample_rate = 48000;
constexpr real_type frequency = 1.0f;

LookupTable make_sine_lut()
{
    return LookupTable([](real_type x) { return std::sin(x); }, 0.0f, 2.0f * M_PI, 1024);
}
} // namespace

TEST(WavetableOscillatorTest, RandomizeChangesOutput)
{
    set_random_seed(1);
    WavetableOscillator reference(make_sine_lut(), sample_rate, frequency);
    WavetableOscillator randomized(make_sine_lut(), sample_rate, frequency);
    randomized.randomize();

    EXPECT_NE(reference.generate_sample(), randomized.generate_sample());
}

TEST(WavetableOscillatorTest, RandomizedOscillatorsDiffer)
{
    set_random_seed(2);
    WavetableOscillator a(make_sine_lut(), sample_rate, frequency);
    WavetableOscillator b(make_sine_lut(), sample_rate, frequency);
    a.randomize();
    b.randomize();

    EXPECT_NE(a.generate_sample(), b.generate_sample());
}

TEST(WavetableOscillatorTest, ResetReturnsToRandomizedPhase)
{
    set_random_seed(3);
    WavetableOscillator osc(make_sine_lut(), sample_rate, frequency);
    osc.randomize();
    real_type first = osc.generate_sample();
    for (int i = 0; i < 100; i++)
    {
        osc.generate_sample();
    }
    osc.reset();

    EXPECT_FLOAT_EQ(first, osc.generate_sample());
}
