#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "audio_toolbox/math/lookup_table.hpp"
#include "audio_toolbox/processors/delay/basic_chorus.hpp"
#include "audio_toolbox/processors/delay/fractional_delay.hpp"
#include "audio_toolbox/processors/delay/integer_delay.hpp"
#include "audio_toolbox/processors/oscillators/wavetable_oscillator.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

// Delay checks on FractionalDelay (and so on the wet signal of BasicChorus) are
// left out until #120 (uninitialized delay range) and #123 (off-by-one read)
// land. The chorus modulation depth is covered by #126.

namespace
{

constexpr uint32_t SAMPLE_RATE = 16000;
constexpr uint32_t MAX_DELAY = 8;
constexpr uint32_t BUFFER_SIZE = 32;

using Buffer = std::array<real_type, BUFFER_SIZE>;

/** @brief Uniform noise in [-1, 1], distinct from zero with probability 1. */
Buffer make_noise()
{
    set_random_seed(1);
    Buffer x;
    for (auto& v : x)
    {
        v = get_random_real(-1.0f, 1.0f);
    }
    return x;
}

std::unique_ptr<WavetableOscillator> make_sine_lfo(real_type frequency)
{
    LookupTable lut([](real_type x) { return std::sin(x); }, 0.0f, 2.0f * M_PI, 128);
    return std::make_unique<WavetableOscillator>(std::move(lut), SAMPLE_RATE, frequency);
}

} // namespace

// IntegerDelay - - - - - - - - - - - - - -

TEST(IntegerDelayTest, DefaultDelayIsMax)
{
    IntegerDelay delay(MAX_DELAY);
    EXPECT_EQ(delay.get_delay(), MAX_DELAY);
}

TEST(IntegerDelayTest, SetDelayIsClippedToMax)
{
    IntegerDelay delay(MAX_DELAY);
    delay.set_delay(3);
    EXPECT_EQ(delay.get_delay(), 3u);
    delay.set_delay(MAX_DELAY + 10);
    EXPECT_EQ(delay.get_delay(), MAX_DELAY);
}

TEST(IntegerDelayTest, ProcessDelaysInput)
{
    const Buffer x = make_noise();
    for (uint32_t d = 0; d <= MAX_DELAY; d++)
    {
        IntegerDelay delay(MAX_DELAY);
        delay.set_delay(d);
        Buffer y;
        delay.process(x.data(), y.data(), BUFFER_SIZE);
        for (uint32_t i = 0; i < BUFFER_SIZE; i++)
        {
            const real_type expected = i >= d ? x[i - d] : 0.0f;
            EXPECT_NEAR(y[i], expected, 1e-6) << "d = " << d << ", i = " << i;
        }
    }
}

TEST(IntegerDelayTest, ResetClearsState)
{
    const Buffer x = make_noise();
    constexpr uint32_t d = 3;
    IntegerDelay delay(MAX_DELAY);
    delay.set_delay(d);
    Buffer y;
    delay.process(x.data(), y.data(), BUFFER_SIZE);

    delay.reset();
    delay.process(x.data(), y.data(), BUFFER_SIZE);
    for (uint32_t i = 0; i < d; i++)
    {
        EXPECT_NEAR(y[i], 0.0f, 1e-6) << "i = " << i;
    }
    for (uint32_t i = d; i < BUFFER_SIZE; i++)
    {
        EXPECT_NEAR(y[i], x[i - d], 1e-6) << "i = " << i;
    }
}

TEST(IntegerDelayTest, RandomizeStaysInRange)
{
    set_random_seed(1);
    constexpr uint32_t rand_min = 2;
    constexpr uint32_t rand_max = 6;
    IntegerDelay delay(MAX_DELAY);
    delay.set_random_range(rand_min, rand_max);
    bool changed = false;
    uint32_t first = 0;
    for (uint32_t i = 0; i < 100; i++)
    {
        delay.randomize();
        EXPECT_GE(delay.get_delay(), rand_min);
        EXPECT_LE(delay.get_delay(), rand_max);
        if (i == 0)
        {
            first = delay.get_delay();
        }
        changed |= delay.get_delay() != first;
    }
    EXPECT_TRUE(changed);
}

TEST(IntegerDelayTest, RandomRangeIsClippedToMax)
{
    IntegerDelay delay(MAX_DELAY);
    delay.set_random_range(1, MAX_DELAY + 10);
    for (uint32_t i = 0; i < 100; i++)
    {
        delay.randomize();
        EXPECT_LE(delay.get_delay(), MAX_DELAY);
    }
}

// FractionalDelay - - - - - - - - - - - - - -

TEST(FractionalDelayTest, ModulationDepth)
{
    FractionalDelay delay(MAX_DELAY, make_sine_lfo(1.0f));
    EXPECT_NEAR(delay.get_modulation_depth(), 0.0f, 1e-6);
    delay.set_modulation_depth(0.5f);
    EXPECT_NEAR(delay.get_modulation_depth(), 0.5f, 1e-6);
}

TEST(FractionalDelayTest, ModulationFrequencyWithoutLfo)
{
    FractionalDelay delay(MAX_DELAY);
    delay.set_modulation_frequency(5.0f);
    EXPECT_NEAR(delay.get_modulation_frequency(), 0.0f, 1e-6);
}

TEST(FractionalDelayTest, SetModulationFrequency)
{
    FractionalDelay delay(MAX_DELAY, make_sine_lfo(1.0f));
    EXPECT_NEAR(delay.get_modulation_frequency(), 1.0f, 1e-6);
    delay.set_modulation_frequency(5.0f);
    EXPECT_NEAR(delay.get_modulation_frequency(), 5.0f, 1e-6);
}

TEST(FractionalDelayTest, ModulationFrequencyIsClippedToNyquist)
{
    FractionalDelay delay(MAX_DELAY, make_sine_lfo(1.0f));
    delay.set_modulation_frequency(SAMPLE_RATE);
    EXPECT_NEAR(delay.get_modulation_frequency(), SAMPLE_RATE / 2.0f, 1e-3);
}

TEST(FractionalDelayTest, RandomModulationFrequencyStaysInRange)
{
    set_random_seed(1);
    FractionalDelay delay(MAX_DELAY, make_sine_lfo(1.0f));
    for (uint32_t i = 0; i < 100; i++)
    {
        delay.set_modulation_frequency(0.1f, 0.5f);
        EXPECT_GE(delay.get_modulation_frequency(), 0.1f);
        EXPECT_LE(delay.get_modulation_frequency(), 0.5f);
    }
}

// BasicChorus - - - - - - - - - - - - - -

TEST(BasicChorusTest, MixIsClipped)
{
    auto chorus = BasicChorus::create(SAMPLE_RATE);
    EXPECT_NEAR(chorus.get_mix(), 1.0f, 1e-6);
    chorus.set_mix(0.3f);
    EXPECT_NEAR(chorus.get_mix(), 0.3f, 1e-6);
    chorus.set_mix(2.0f);
    EXPECT_NEAR(chorus.get_mix(), 1.0f, 1e-6);
    chorus.set_mix(-1.0f);
    EXPECT_NEAR(chorus.get_mix(), 0.0f, 1e-6);

    auto clipped =
        BasicChorus::create(SAMPLE_RATE, BasicChorus::Preset::SlowLFOModulator, 3, 1024, 0.1f, 0.0f, 300.0f, 1.5f);
    EXPECT_NEAR(clipped.get_mix(), 1.0f, 1e-6);
}

TEST(BasicChorusTest, GetDepth)
{
    auto chorus = BasicChorus::create(SAMPLE_RATE, BasicChorus::Preset::SlowLFOModulator, 3, 1024, 0.2f);
    EXPECT_NEAR(chorus.get_depth(), 0.2f, 1e-6);
    chorus.set_depth(0.5f);
    EXPECT_NEAR(chorus.get_depth(), 0.5f, 1e-6);
}

TEST(BasicChorusTest, DryMixPassesInputThrough)
{
    const Buffer x = make_noise();
    auto chorus = BasicChorus::create(SAMPLE_RATE);
    chorus.set_mix(0.0f);
    Buffer y;
    chorus.process(x.data(), y.data(), BUFFER_SIZE);
    expect_all_near(x.data(), y.data(), BUFFER_SIZE);
}

TEST(BasicChorusTest, ResetClearsState)
{
    const Buffer x = make_noise();
    auto chorus = BasicChorus::create(SAMPLE_RATE,
                                      BasicChorus::Preset::SlowLFOModulator,
                                      3,
                                      1024,
                                      0.1f,
                                      0.0f,
                                      static_cast<real_type>(MAX_DELAY));
    Buffer y;
    chorus.process(x.data(), y.data(), BUFFER_SIZE);

    chorus.reset();
    const Buffer zeros{};
    chorus.process(zeros.data(), y.data(), BUFFER_SIZE);
    expect_all_near(zeros.data(), y.data(), BUFFER_SIZE);
}
