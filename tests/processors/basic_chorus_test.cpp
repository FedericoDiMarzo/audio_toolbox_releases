#include "audio_toolbox/processors/delay/basic_chorus.hpp"

#include <cmath>
#include <memory>
#include <vector>

#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t SAMPLE_RATE = 16000;
constexpr real_type DELAY = 100.0f;
constexpr uint32_t NUM_SAMPLES = SAMPLE_RATE;

/**
 * @brief A chorus with a single delay line of DELAY samples, modulated by a 5 Hz sine LFO.
 *
 * @param depth Chorus depth.
 * @param delay_line If not null, set to the chorus' delay line.
 */
BasicChorus make_chorus(real_type depth, FractionalDelay** delay_line = nullptr)
{
    LookupTable lut([](real_type x) { return std::sin(x); }, 0.0f, 2.0f * M_PI, 1024);
    auto lfo = std::make_unique<WavetableOscillator>(lut, SAMPLE_RATE, 5.0f);
    auto dl = std::make_unique<FractionalDelay>(2.0f * DELAY, std::move(lfo));
    dl->set_random_range(0.0f, 2.0f * DELAY);
    dl->set_delay(DELAY);
    if (delay_line)
    {
        *delay_line = dl.get();
    }
    std::vector<std::unique_ptr<FractionalDelay>> delay_lines;
    delay_lines.push_back(std::move(dl));
    return BasicChorus(delay_lines, depth, 1.0f);
}

std::vector<real_type> render(BasicChorus& chorus)
{
    std::vector<real_type> out(NUM_SAMPLES);
    for (uint32_t i = 0; i < NUM_SAMPLES; i++)
    {
        real_type x = std::sin(2.0f * M_PI * 440.0f * i / SAMPLE_RATE);
        chorus.process_sample(&x, &out[i]);
    }
    return out;
}

} // namespace

TEST(BasicChorusTest, SetDepthSetsModulationDepth)
{
    FractionalDelay* dl = nullptr;
    auto chorus = make_chorus(0.5f, &dl);
    EXPECT_FLOAT_EQ(chorus.get_depth(), 0.5f);
    EXPECT_FLOAT_EQ(dl->get_modulation_depth(), 0.5f * DELAY);

    chorus.set_depth(0.2f);
    EXPECT_FLOAT_EQ(dl->get_modulation_depth(), 0.2f * DELAY);
}

TEST(BasicChorusTest, SetDepthIsIdempotent)
{
    FractionalDelay* dl = nullptr;
    auto chorus = make_chorus(0.0f, &dl);
    chorus.set_depth(0.5f);
    chorus.set_depth(0.5f);
    EXPECT_FLOAT_EQ(dl->get_modulation_depth(), 0.5f * DELAY);

    auto once = make_chorus(0.5f);
    auto out_twice = render(chorus);
    auto out_once = render(once);
    expect_all_near(out_twice.data(), out_once.data(), NUM_SAMPLES);
}

TEST(BasicChorusTest, ModulatesTheDelay)
{
    auto chorus = make_chorus(0.5f);
    auto plain = make_chorus(0.0f);
    auto out_chorus = render(chorus);
    auto out_plain = render(plain);

    real_type max_diff = 0.0f;
    for (uint32_t i = 0; i < NUM_SAMPLES; i++)
    {
        max_diff = std::max(max_diff, std::abs(out_chorus[i] - out_plain[i]));
    }
    EXPECT_GT(max_diff, 0.1f);
}
