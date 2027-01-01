#include "audio_toolbox/processors/filters/virtual_analog_filter_ladder.hpp"
#include "audio_toolbox/processors/filters/virtual_analog_filter_one_pole.hpp"

#include <vector>

#include "test_utilities.hpp"

using namespace audio_toolbox;

using FilterType = BaseFilter::FilterType;

namespace
{

constexpr uint32_t kSampleRate = 48000;
constexpr real_type kFrequency = 1000.0f;
constexpr real_type kResonance = 0.8f;
constexpr uint32_t kNumSamples = 256;

std::vector<real_type> impulse_response(BaseFilter& filter)
{
    std::vector<real_type> response(kNumSamples);
    for (uint32_t i = 0; i < kNumSamples; i++)
    {
        response[i] = filter.filter_sample(i == 0 ? 1.0f : 0.0f);
    }
    return response;
}

void expect_same_response(BaseFilter& a, BaseFilter& b)
{
    std::vector<real_type> ra = impulse_response(a);
    std::vector<real_type> rb = impulse_response(b);
    for (uint32_t i = 0; i < kNumSamples; i++)
    {
        EXPECT_FLOAT_EQ(ra[i], rb[i]) << "sample " << i;
    }
}

} // namespace

TEST(VirtualAnalogFilterTest, LadderIsConfiguredByConstructor)
{
    for (FilterType type : { FilterType::LowPass, FilterType::HighPass })
    {
        for (uint32_t num_poles : { 2u, 4u })
        {
            VirtualAnalogFilterLadder constructed(kSampleRate, kFrequency, kResonance, num_poles, type);
            VirtualAnalogFilterLadder explicitly_set(kSampleRate, kFrequency, kResonance, num_poles, type);
            explicitly_set.set_frequency(kFrequency);
            expect_same_response(constructed, explicitly_set);
        }
    }
}

TEST(VirtualAnalogFilterTest, SetFrequencyUpdatesGetFrequency)
{
    VirtualAnalogFilter1P one_pole(kSampleRate, kFrequency);
    one_pole.set_frequency(2000.0f);
    EXPECT_FLOAT_EQ(one_pole.get_frequency(), 2000.0f);

    VirtualAnalogFilterLadder ladder(kSampleRate, kFrequency, kResonance);
    ladder.set_frequency(3000.0f);
    EXPECT_FLOAT_EQ(ladder.get_frequency(), 3000.0f);
}

TEST(VirtualAnalogFilterTest, OnePoleSetSampleRateRecomputesCoefficients)
{
    for (FilterType type : { FilterType::LowPass, FilterType::HighPass })
    {
        VirtualAnalogFilter1P changed(kSampleRate, kFrequency, type);
        changed.set_sample_rate(2 * kSampleRate);
        VirtualAnalogFilter1P reference(2 * kSampleRate, kFrequency, type);
        EXPECT_EQ(changed.get_sample_rate(), 2 * kSampleRate);
        expect_same_response(changed, reference);
    }
}

TEST(VirtualAnalogFilterTest, LadderSetSampleRateRecomputesCoefficients)
{
    for (FilterType type : { FilterType::LowPass, FilterType::HighPass })
    {
        VirtualAnalogFilterLadder changed(kSampleRate, kFrequency, kResonance, 4, type);
        changed.set_sample_rate(2 * kSampleRate);
        VirtualAnalogFilterLadder reference(2 * kSampleRate, kFrequency, kResonance, 4, type);
        EXPECT_EQ(changed.get_sample_rate(), 2 * kSampleRate);
        expect_same_response(changed, reference);
    }
}
