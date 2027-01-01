#include "audio_toolbox/processors/filters/biquad.hpp"

#include <algorithm>
#include <cmath>

#include "test_utilities.hpp"

using namespace audio_toolbox;

using BFT = BiquadFilterType;

class BiquadTest : public ::testing::Test
{
  protected:
    void SetUp() override {}

    void TearDown() override {}

    unsigned int sample_rate = 16000;
    real_type freq = 1000.0f;
    real_type q = 0.707f;
    real_type gain_db = 0.0f;
    Biquad lpf{ BFT::Lowpass, sample_rate, freq, q };
    Biquad hpf{ BFT::Highpass, sample_rate, freq, q };
    Biquad lsf{ BFT::Lowshelf, sample_rate, freq, q, gain_db };
    Biquad hsf{ BFT::Highshelf, sample_rate, freq, q, gain_db };
    Biquad bpf{ BFT::Bandpass, sample_rate, freq, q };
    Biquad notch{ BFT::Notch, sample_rate, freq, q };
    Biquad allpass{ BFT::Allpass, sample_rate, freq, q };
    Biquad peak{ BFT::Peak, sample_rate, freq, q, gain_db };
};

TEST_F(BiquadTest, IsStable)
{
    EXPECT_TRUE(lpf.is_stable());
    EXPECT_TRUE(hpf.is_stable());
    EXPECT_TRUE(lsf.is_stable());
    EXPECT_TRUE(hsf.is_stable());
    EXPECT_TRUE(bpf.is_stable());
    EXPECT_TRUE(notch.is_stable());
    EXPECT_TRUE(allpass.is_stable());
    EXPECT_TRUE(peak.is_stable());
}

TEST_F(BiquadTest, SetKeepsState)
{
    // A slow sine through a lowpass: changing the cutoff mid-signal must not
    // zero the state, so the output stays continuous across the change.
    const real_type sine_freq = 50.0f;
    const uint32_t change_at = sample_rate / 2;
    real_type max_step_before = 0;
    real_type step_at_change = 0;
    real_type prev_y = 0;
    for (uint32_t t = 0; t < sample_rate; t++)
    {
        if (t == change_at)
        {
            lpf.design(BFT::Lowpass, sample_rate, 1500.0f, q);
        }
        real_type x = std::sin(2 * M_PI * sine_freq * t / sample_rate);
        real_type y;
        lpf.process_sample(&x, &y);
        real_type step = std::abs(y - prev_y);
        if (t > sample_rate / 10 && t < change_at)
        {
            max_step_before = std::max(max_step_before, step);
        }
        if (t == change_at)
        {
            step_at_change = step;
        }
        prev_y = y;
    }
    EXPECT_LT(step_at_change, 1.5f * max_step_before);
}

TEST_F(BiquadTest, ResetClearsState)
{
    for (uint32_t t = 0; t < 100; t++)
    {
        real_type x = 1.0f;
        real_type y;
        lpf.process_sample(&x, &y);
    }
    lpf.set(0.1f, 0.2f, 0.1f, -0.5f, 0.2f);
    real_type x = 0.0f;
    real_type y;
    lpf.process_sample(&x, &y);
    EXPECT_NE(y, 0.0f); // set() kept the state

    lpf.reset();
    Biquad fresh{ 0.1f, 0.2f, 0.1f, -0.5f, 0.2f };
    for (uint32_t t = 0; t < 10; t++)
    {
        real_type in = t == 0 ? 1.0f : 0.0f;
        real_type y_reset, y_fresh;
        lpf.process_sample(&in, &y_reset);
        fresh.process_sample(&in, &y_fresh);
        EXPECT_FLOAT_EQ(y_reset, y_fresh);
    }
}
