#include "audio_toolbox/core/seekable_audio_buffer.hpp"

#include <algorithm>

using namespace audio_toolbox;

SeekableAudioBuffer::SeekableAudioBuffer(uint32_t num_samples, uint32_t num_channels, uint32_t update_block_len)
    : AudioBuffer(num_samples, num_channels),
      loop_len(num_samples),
      samples_left(num_samples),
      seek_ptr(get_read_ptr()),
      update_block_len(update_block_len)
{
}

void SeekableAudioBuffer::copy_block_to(real_type* output) noexcept
{
    // Only a loop shorter than one block leaves fewer samples than a block.
    const uint32_t num_values = std::min(samples_left, update_block_len) * get_num_channels();
    const uint32_t block_values = update_block_len * get_num_channels();
    std::copy(seek_ptr, seek_ptr + num_values, output);
    std::fill(output + num_values, output + block_values, real_type(0));
}

void SeekableAudioBuffer::reset()
{
    seek_ptr = get_read_ptr();
    samples_left = loop_len;
}

void SeekableAudioBuffer::update()
{
    // Advance only if the next block still fits entirely inside the loop.
    if (samples_left >= update_block_len && samples_left - update_block_len >= update_block_len)
    {
        seek_ptr += update_block_len * get_num_channels();
        samples_left -= update_block_len;
    }
    else
    {
        reset();
    }
}

void SeekableAudioBuffer::set_loop_len(uint32_t loop_len) noexcept
{
    // The constructor takes a uint32_t num_samples, so the result fits in a uint32_t.
    this->loop_len = static_cast<uint32_t>(std::min<uint64_t>(loop_len, get_num_samples()));
    reset();
}
