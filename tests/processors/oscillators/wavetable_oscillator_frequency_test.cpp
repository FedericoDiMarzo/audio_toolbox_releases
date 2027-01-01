#include "audio_toolbox/processors/oscillators/wavetable_oscillator.hpp"

#include <cmath>
#include <numbers>

#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t SAMPLE_RATE = 1000;
constexpr uint32_t NUM_SAMPLES = 4096;
constexpr real_type TWO_PI = 2.0f * std::numbers::pi_v<real_type>;

LookupTable make_sine_lut()
{
    return LookupTable([](float x) { return std::sin(x); }, 0.0f, TWO_PI, 4096);
}

std::vector<real_type> render(real_type frequency, real_type phase = 0.0f)
{
    WavetableOscillator osc(make_sine_lut(), SAMPLE_RATE, frequency, phase);
    std::vector<real_type> out(NUM_SAMPLES);
    for (auto& y : out)
    {
        y = osc.generate_sample();
    }
    return out;
}

/** Sampled sin(2 pi f n / fs + 2 pi phase), the ideal output. */
real_type expected(real_type frequency, uint32_t n, real_type phase = 0.0f)
{
    double cycles = static_cast<double>(frequency) * n / SAMPLE_RATE + phase;
    return static_cast<real_type>(std::sin(2.0 * std::numbers::pi * (cycles - std::floor(cycles))));
}

void expect_matches(const std::vector<real_type>& out, real_type frequency, real_type phase = 0.0f)
{
    for (uint32_t n = 0; n < out.size(); n++)
    {
        ASSERT_NEAR(out[n], expected(frequency, n, phase), 2e-2f) << "n = " << n << ", f = " << frequency;
    }
}

} // namespace

TEST(WavetableOscillatorFrequencyTest, PositiveFrequency)
{
    expect_matches(render(13.0f), 13.0f);
}

TEST(WavetableOscillatorFrequencyTest, NegativeFrequencyPlaysBackwards)
{
    expect_matches(render(-13.0f), -13.0f);
    expect_matches(render(-13.0f, 0.25f), -13.0f, 0.25f);
}

TEST(WavetableOscillatorFrequencyTest, FrequencyAboveSampleRateAliases)
{
    // Several periods per sample: must alias like a sampled sine, not run away.
    expect_matches(render(3.0f * SAMPLE_RATE + 13.0f), 13.0f);
    expect_matches(render(-3.0f * SAMPLE_RATE - 13.0f), -13.0f);
}

TEST(WavetableOscillatorFrequencyTest, SetFrequencyStoresValueUnchanged)
{
    WavetableOscillator osc(make_sine_lut(), SAMPLE_RATE, 1.0f);
    osc.set_frequency(-2500.0f);
    EXPECT_FLOAT_EQ(osc.get_frequency(), -2500.0f);
}

TEST(WavetableOscillatorFrequencyTest, NonFiniteFrequencyKeepsOutputFinite)
{
    WavetableOscillator osc(make_sine_lut(), SAMPLE_RATE, 1.0f);
    osc.set_frequency(std::nanf(""));
    for (uint32_t n = 0; n < 16; n++)
    {
        EXPECT_TRUE(std::isfinite(osc.generate_sample()));
    }
}
