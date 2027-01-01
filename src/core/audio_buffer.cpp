#include "audio_toolbox/core/audio_buffer.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>

using namespace audio_toolbox;

namespace
{
// Extra bytes malloc'd by pffft_aligned_malloc to align the pointer.
constexpr size_t aligned_malloc_padding = 64;

// Largest element count whose size in bytes, plus the alignment padding, fits in a size_t.
constexpr uint64_t max_num_elements = (std::numeric_limits<size_t>::max() - aligned_malloc_padding) / sizeof(real_type);
} // namespace

AudioBuffer::AudioBuffer(uint64_t num_samples, uint32_t num_channels)
    : num_samples(num_samples),
      num_channels(num_channels)
{
    // Checked by division so that num_samples * num_channels cannot wrap around.
    if (num_channels != 0 && num_samples > max_num_elements / num_channels)
    {
        AT_THROW_M(std::length_error, "AudioBuffer size is too large.");
    }

    buffer = (real_type*)pffft_aligned_malloc(static_cast<size_t>(size()) * sizeof(real_type));
    if (buffer == nullptr)
    {
#if AT_NO_EXCEPTIONS == 1
        std::terminate();
#else
        throw std::bad_alloc();
#endif
    }
    clear();
}

AudioBuffer::~AudioBuffer()
{
    pffft_aligned_free(buffer);
}

void AudioBuffer::move_operator_implementation(AudioBuffer& other, AudioBuffer& target)
{
    target.buffer = other.buffer;
    target.num_samples = other.num_samples;
    target.num_channels = other.num_channels;
    other.buffer = nullptr;
    other.num_samples = 0;
    other.num_channels = 0;
}

AudioBuffer::AudioBuffer(AudioBuffer&& other)
{
    move_operator_implementation(other, *this);
}

AudioBuffer& AudioBuffer::operator=(AudioBuffer&& other) noexcept
{
    if (this != &other)
    {
        pffft_aligned_free(buffer);
        move_operator_implementation(other, *this);
    }
    return *this;
}

void AudioBuffer::copy_to(real_type* output) const noexcept
{
    std::copy(buffer, buffer + size(), output);
}

void AudioBuffer::copy_from(const real_type* input) noexcept
{
    std::copy(input, input + size(), buffer);
}

void AudioBuffer::copy_channel_to(uint32_t channel, AudioBuffer& dst) noexcept
{
    for (uint64_t i = 0; i < num_samples; i++)
    {
        dst[i] = buffer[i * num_channels + channel];
    }
}

void AudioBuffer::copy_channel_from(uint32_t channel, AudioBuffer& src) noexcept
{
    for (uint64_t i = 0; i < num_samples; i++)
    {
        buffer[i * num_channels + channel] = src[i];
    }
}

void AudioBuffer::clear() noexcept
{
    std::fill_n(buffer, size(), real_type(0));
}

void AudioBuffer::scale(real_type gain) noexcept
{
    apply_gain(buffer, size(), gain);
}

void AudioBuffer::scale_db(real_type gain_db) noexcept
{
    apply_gain_db(buffer, size(), gain_db);
}

void* AudioBuffer::pffft_aligned_malloc(size_t nb_bytes)
{
    if (nb_bytes > std::numeric_limits<size_t>::max() - aligned_malloc_padding)
        return (void*)0;
    void *p, *p0 = malloc(nb_bytes + aligned_malloc_padding);
    if (!p0)
        return (void*)0;
    p = (void*)(((size_t)p0 + 64) & (~((size_t)(64 - 1))));
    *((void**)p - 1) = p0;
    return p;
}

void AudioBuffer::pffft_aligned_free(void* p)
{
    if (p)
        free(*((void**)p - 1));
}
