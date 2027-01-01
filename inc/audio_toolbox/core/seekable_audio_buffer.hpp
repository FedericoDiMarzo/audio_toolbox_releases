#pragma once

#include <complex>
#include <cstdint>

#include "audio_toolbox/core/audio_buffer.hpp"
#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/math/math.hpp"
#include "audio_toolbox/static/templates_utilities.hpp"

namespace audio_toolbox
{

/**
 * @brief Audio buffer that can be seeked and looped.
 */
class SeekableAudioBuffer : public AudioBuffer
{
    // Attributes // == == == == == == == == == == == == == == == == == == == ==

    uint32_t loop_len;
    uint32_t samples_left;
    const real_type* seek_ptr;
    uint32_t update_block_len;

    // Construction/Move // == == == == == == == == == == == == == == == == == ==

  public:
    AT_DISABLE_COPY_M(SeekableAudioBuffer);

    /**
     * @param num_samples Number of samples per channel.
     * @param num_channels Number of channels.
     * @param update_block_len Number of samples considered to update the seek
     * pointer when calling update().
     */
    SeekableAudioBuffer(uint32_t num_samples, uint32_t num_channels = 1, uint32_t update_block_len = 1);
    SeekableAudioBuffer(SeekableAudioBuffer&& other) = default;
    SeekableAudioBuffer& operator=(SeekableAudioBuffer&& other) noexcept = default;
    ~SeekableAudioBuffer() = default;

    // Getters/Setters // == == == == == == == == == == == == == == == == == == ==

    inline const real_type* get_seek_ptr() const noexcept
    {
        return seek_ptr;
    }

    inline uint32_t get_update_block_len() const noexcept
    {
        return update_block_len;
    }

    inline uint32_t get_samples_left() const noexcept
    {
        return samples_left;
    }

    /**
     * @brief Set the length of the loop.
     *
     * @note If the loop len is greater than the buffer len the loop len is set
     * to the buffer len.
     *
     * @note The buffer is reset.
     * @param loop_len Length of the loop in samples per channel.
     */
    void set_loop_len(uint32_t loop_len) noexcept;

    // Copy // == == == == == == == == == == == == == == == == == == == == == ==
    /**
     * @brief Copy the current update block to a raw buffer.
     *
     * @param output Raw buffer to copy to. Should have the same len as the
     * block. If the loop is shorter than one block, the samples past the end
     * of the loop are set to zero.
     */
    void copy_block_to(real_type* output) noexcept;

    // Processing // == == == == == == == == == == == == == == == == == == == ==

    void reset();

    /**
     * @brief Update the seek pointer to the next block.
     *
     * @note When the next block would not fit entirely inside the loop, the
     * seek pointer is reset to the start of the buffer, so the last
     * loop_len % update_block_len samples of the loop are skipped.
     */
    // TODO: Crossfade when looping back
    void update();
};

} // namespace audio_toolbox
