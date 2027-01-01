#pragma once

#include <cstdint>

#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/math/math.hpp"
#include "audio_toolbox/static/macros.hpp"
#include "audio_toolbox/static/templates_utilities.hpp"

namespace audio_toolbox
{

/**
 * @brief Buffer containing interleaved audio samples.
 */
class AudioBuffer
{
    // Attributes // == == == == == == == == == == == == == == == == == == == ==

    real_type* buffer;
    uint64_t num_samples;
    uint32_t num_channels;

    // Construction/Move // == == == == == == == == == == == == == == == == == ==

  public:
    AT_DISABLE_COPY_M(AudioBuffer);

    /**
     * @param num_samples Number of samples per channel.
     * @param num_channels Number of channels.
     * @throws std::length_error If the buffer size in bytes does not fit in a size_t.
     * @throws std::bad_alloc If the allocation fails.
     */
    AudioBuffer(uint64_t num_samples, uint32_t num_channels = 1);
    AudioBuffer(AudioBuffer&& other);
    AudioBuffer& operator=(AudioBuffer&& other) noexcept;
    ~AudioBuffer();

    // Getters // == == == == == == == == == == == == == == == == == == == == ==

    inline uint64_t get_num_samples() const noexcept
    {
        return num_samples;
    }

    inline uint32_t get_num_channels() const noexcept
    {
        return num_channels;
    }

    /**
     * @brief Total number of values in the buffer (num_samples * num_channels).
     */
    inline uint64_t size() const noexcept
    {
        return num_samples * num_channels;
    }

    // R/W Access // == == == == == == == == == == == == == == == == == == == ==

    /**
     * @brief Write access to the underlying buffer.
     *
     * @param index Index of the buffer.
     * @return Reference to the buffer at the given index.
     */
    inline real_type& operator[](uint64_t index) noexcept
    {
        return buffer[index];
    }

    /**
     * @brief Read access to the underlying buffer.
     *
     * @param index Index of the buffer.
     * @return Const reference to the buffer at the given index.
     */
    inline const real_type& operator[](uint64_t index) const noexcept
    {
        return buffer[index];
    }

    // Begin and end iterators wrap the raw buffer.
    inline real_type* begin() noexcept
    {
        return buffer;
    }

    inline const real_type* begin() const noexcept
    {
        return buffer;
    }

    inline real_type* end() noexcept
    {
        return buffer + size();
    }

    inline const real_type* end() const noexcept
    {
        return buffer + size();
    }

    /**
     * @brief Read-only pointer to the underlying buffer.
     */
    inline const real_type* get_read_ptr() const noexcept
    {
        return buffer;
    }

    /**
     * @brief Mutable pointer to the underlying buffer.
     *
     * Not available on a const buffer: use get_read_ptr() there.
     */
    inline real_type* get_write_ptr() noexcept
    {
        return buffer;
    }

    // Copy // == == == == == == == == == == == == == == == == == == == == ==

    /**
     * @brief Copy the content of the buffer to a raw buffer.
     *
     * @param output Target buffer (num_samples * num_channels).
     */
    void copy_to(real_type* output) const noexcept;

    /**
     * @brief Copy the content of a raw buffer to the buffer.
     *
     * @param input Input buffer (num_samples * num_channels).
     */
    void copy_from(const real_type* input) noexcept;

    /**
     * @brief Copy one channel of this buffer into a mono buffer.
     *
     * Reads from this buffer and writes into `dst`.
     *
     * @param channel Channel of this buffer to read.
     * @param dst Target mono buffer. Should have the same num_samples as this
     * buffer.
     */
    void copy_channel_to(uint32_t channel, AudioBuffer& dst) noexcept;

    /**
     * @brief Overwrite one channel of this buffer with a mono buffer.
     *
     * Reads from `src` and writes into this buffer.
     *
     * @param channel Channel of this buffer to write.
     * @param src Source mono buffer. Should have the same num_samples as this
     * buffer.
     */
    void copy_channel_from(uint32_t channel, AudioBuffer& src) noexcept;

    /**
     * @brief Interleave multiple mono buffers into one.
     *
     * @tparam Args Variadic template for the mono buffers.
     * @param buffers Mono buffers to interleave.
     * They should all have the same num_samples as the target.
     */
    template <typename... Args>
    void interleave_from(Args&... buffers) noexcept;

    // Operations on the buffer // == == == == == == == == == == == == == == == ==

    /**
     * @brief Set all the the values of the buffer to 0.
     */
    void clear() noexcept;

    /**
     * @brief Apply a gain to the buffer.
     *
     * @param gain Linear gain.
     */
    void scale(real_type gain) noexcept;

    /**
     * @brief Apply a gain in dB to the buffer.
     *
     * @param gain_db Gain in dB.
     */
    void scale_db(real_type gain_db) noexcept;

    // Private Methods // == == == == == == == == == == == == == == == == == == ==

  private:
    // Custom aligned allocation for pffft compatibility.
    void pffft_aligned_free(void* p);
    void* pffft_aligned_malloc(size_t nb_bytes);
    void move_operator_implementation(audio_toolbox::AudioBuffer& target, audio_toolbox::AudioBuffer& source);

    // == == == == == == == == == == == == == == == == == == == == == == == == ==
};

// Interleave implementation
template <typename... Args>
void AudioBuffer::interleave_from(Args&... buffers) noexcept
{
    // Checking the number of buffers and their type at compile time.
    static_assert(sizeof...(buffers) > 0, "At least one buffer must be provided.");
    static_assert((std::is_same_v<std::remove_cvref_t<Args>, AudioBuffer> && ...),
                  "All arguments must be of type AudioBuffer.");

    const AudioBuffer* buffer_ptrs[] = { &buffers... };
    uint32_t num_buffers = static_cast<uint32_t>(sizeof...(buffers));
    uint32_t selected_channels = std::min(num_buffers, num_channels);

    for (uint64_t i = 0; i < num_samples; i++)
    {
        for (uint32_t j = 0; j < selected_channels; j++)
        {
            real_type value = buffer_ptrs[j]->get_read_ptr()[i];
            buffer[i * num_channels + j] = value;
        }
    }
}
} // namespace audio_toolbox
