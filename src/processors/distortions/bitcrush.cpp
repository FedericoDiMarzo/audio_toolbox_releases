#include "audio_toolbox/processors/distortions/bitcrush.hpp"

#include <algorithm>
#include <bit>

using namespace audio_toolbox;

BitCrush::BitCrush(uint8_t bit_depth, uint32_t downsample_factor, real_type clip_threshold)
{
    set_bit_depth(bit_depth);
    set_downsample_factor(downsample_factor);
    set_clip_threshold(clip_threshold);
    reset();
}

void BitCrush::reset() noexcept
{
    downsample_count = 0;
    last_sample = 0;
    next_sample = 0;
}

void BitCrush::set_bit_depth(uint8_t bit_depth) noexcept
{
    this->bit_depth = std::min(bit_depth, MAX_BIT_DEPTH);
}

void BitCrush::set_downsample_factor(uint32_t downsample_factor) noexcept
{
    this->downsample_factor = std::max<uint32_t>(downsample_factor, 1);
}

void BitCrush::set_clip_threshold(real_type clip_threshold) noexcept
{
    this->clip_threshold = clip_threshold;
}

void BitCrush::process_sample(const real_type* input, real_type* output) noexcept
{
    // Clipping
    real_type sample = std::max(-clip_threshold, std::min(clip_threshold, input[0]));

    // Downsampling
    downsample_count++;
    if (downsample_count >= downsample_factor)
    {
        downsample_count = 0;
        last_sample = next_sample;
        next_sample = sample;
    }

    // Linear interpolation
    sample = last_sample + (next_sample - last_sample) * ((float)downsample_count / downsample_factor);

    // Bitcrushing: keep the top bit_depth bits of the float mantissa
    static_assert(sizeof(float) == sizeof(uint32_t));
    const uint32_t removed_bits = MAX_BIT_DEPTH - bit_depth;
    uint32_t bits = std::bit_cast<uint32_t>(static_cast<float>(sample));
    uint32_t mantissa = bits & 0x007FFFFF;
    mantissa = (mantissa >> removed_bits) << removed_bits;
    bits = (bits & 0xFF800000) | mantissa;

    output[0] = std::bit_cast<float>(bits);
}
