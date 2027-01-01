#include "audio_toolbox/processors/distortions/bitcrush.hpp"

#include <cmath>
#include <vector>

#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

/// Returns a 1 kHz sine at 48 kHz with the given length.
std::vector<real_type> make_sine(size_t length)
{
    std::vector<real_type> signal(length);
    for (size_t n = 0; n < length; ++n)
    {
        signal[n] = 0.8f * std::sin(2.0f * static_cast<real_type>(M_PI) * 1000.0f * n / 48000.0f);
    }
    return signal;
}

/// Runs the signal through the crusher and returns the max absolute error
/// against the input. With downsample_factor 1 the output lags the input by
/// one sample.
real_type max_error(BitCrush& crusher, const std::vector<real_type>& input)
{
    real_type error = 0;
    real_type previous = 0;
    for (real_type x : input)
    {
        real_type y;
        crusher.process_sample(&x, &y);
        EXPECT_TRUE(std::isfinite(y));
        error = std::max(error, std::abs(y - previous));
        previous = x;
    }
    return error;
}

} // namespace

TEST(BitCrushTest, ZeroDownsampleFactorIsSafe)
{
    BitCrush crusher(BitCrush::MAX_BIT_DEPTH, 0);
    const auto input = make_sine(512);
    EXPECT_LT(max_error(crusher, input), 1e-6f);

    crusher.set_downsample_factor(0);
    crusher.reset();
    EXPECT_LT(max_error(crusher, input), 1e-6f);
}

TEST(BitCrushTest, HigherBitDepthGivesSmallerError)
{
    const auto input = make_sine(512);
    real_type previous_error = 0;
    for (uint8_t bit_depth : { 2, 4, 8, 16 })
    {
        BitCrush crusher(bit_depth);
        real_type error = max_error(crusher, input);
        if (bit_depth > 2)
        {
            EXPECT_LT(error, previous_error) << "bit_depth " << int(bit_depth);
        }
        previous_error = error;
    }
    EXPECT_GT(previous_error, 0.0f);
}

TEST(BitCrushTest, FullBitDepthIsTransparent)
{
    const auto input = make_sine(512);
    BitCrush crusher(BitCrush::MAX_BIT_DEPTH);
    EXPECT_EQ(max_error(crusher, input), 0.0f);

    BitCrush clamped(255);
    EXPECT_EQ(max_error(clamped, input), 0.0f);
}
