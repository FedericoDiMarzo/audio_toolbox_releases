#pragma once

/*
  Adapted from
  https://github.com/paulnasca/paulstretch_python
  Differently from the rest of this codebase, this implementation is not
  licensed under the MIT License. Instead, it is provided under the GNU
  General Public License v3.0.
*/
#include <cstdint>
#include <memory>
#include <vector>

#include "audio_toolbox/core/audio_buffer.hpp"
#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/math/random.hpp"
#include "audio_toolbox/processors/spectral/fft.hpp"
#include "audio_toolbox/static/macros.hpp"

namespace audio_toolbox
{

/**
 * @brief Immutable resources shared by PaulStretch instances: one FFT setup
 * and one analysis/synthesis window per FFT size.
 *
 * Build it once, off the audio thread (it allocates and can throw), and keep
 * it alive while any PaulStretch references it. Any number of instances, on
 * any number of threads, can share it.
 */
class PaulStretchResources
{
    std::vector<std::unique_ptr<FFT>> ffts;
    std::vector<std::unique_ptr<AudioBuffer>> windows;
    uint32_t max_fft_size = 0;
    uint32_t max_work_size = 0;

  public:
    AT_DISABLE_COPY_AND_MOVE_M(PaulStretchResources);

    /**
     * @param fft_sizes FFT sizes to prepare, selected by index with
     * PaulStretch::set_fft_index(). Each must be a power of two, at least
     * FFT::MIN_FFT_SIZE (32).
     * The window size equals the FFT size, and the hop is half of it.
     */
    explicit PaulStretchResources(const std::vector<uint32_t>& fft_sizes);
    ~PaulStretchResources() = default;

    inline uint32_t get_num_sizes() const noexcept
    {
        return static_cast<uint32_t>(ffts.size());
    }

    inline uint32_t get_fft_size(uint32_t index) const noexcept
    {
        return ffts[index]->get_fft_size();
    }

    inline uint32_t get_max_fft_size() const noexcept
    {
        return max_fft_size;
    }

    /**
     * @brief Largest FFT scratch, in floats, over all the sizes.
     */
    inline uint32_t get_max_work_size() const noexcept
    {
        return max_work_size;
    }

    /**
     * @brief FFT of a size. Use only its const, scratch-taking methods.
     */
    inline const FFT& get_fft(uint32_t index) const noexcept
    {
        return *ffts[index];
    }

    /**
     * @brief Periodic square-root Hann window of a size (FFT size samples).
     */
    inline const real_type* get_window(uint32_t index) const noexcept
    {
        return windows[index]->get_read_ptr();
    }
};

/**
 * @brief Extreme time stretching (PaulStretch) of a source the caller owns.
 *
 * Every hop (half an FFT window) the analysis window slides by one hop and
 * the next hop is read from the source at the current position. The window
 * is then windowed (square-root Hann), transformed, passed to the optional
 * spectral hook, phase randomized, transformed back, windowed again and
 * overlap-added. Scanning the source slower than real time stretches it.
 *
 * The instance is mono and doesn't own the audio: it reads a view that many
 * instances can share. The caller drives the read position, in source
 * samples. Each analysis window is centred on the position, so the output
 * lags the position by get_latency() (one hop): at rate 1 and without phase
 * randomization, the output is the source delayed by one hop.
 *
 * Construction allocates (scratch for the largest FFT size). Everything else
 * is real-time safe: no allocation, locks or exceptions. The instance is not
 * thread safe: set it from the thread that calls process().
 */
class PaulStretch
{
  public:
    /**
     * @brief Called on each frame after the forward FFT and before the phase
     * randomization. It can change the spectrum in place, for instance to
     * move its magnitudes for a pitch shift.
     *
     * @param user The pointer given to set_spectral_hook().
     * @param spectrum Spectrum (n_freqs, 2), interleaved real and imaginary.
     * @param scratch Free scratch of 2 * n_freqs floats.
     * @param n_freqs Number of frequencies, fft_size / 2 + 1.
     * @param fft_size FFT size of the frame.
     */
    using SpectralHook =
        void (*)(void* user, real_type* spectrum, real_type* scratch, uint32_t n_freqs, uint32_t fft_size);

    AT_DISABLE_COPY_AND_MOVE_M(PaulStretch);

    /**
     * @param resources Shared FFTs and windows. Must outlive the instance.
     * @param seed Seed of the phase randomization.
     */
    explicit PaulStretch(const PaulStretchResources& resources, uint32_t seed = 1);
    ~PaulStretch() = default;

    // Source // == == == == == == == == == == == == == == == == == == == == ==

    /**
     * @brief Set the audio to read. Not copied: it must stay valid while in
     * use. Reads outside [0, length) give silence.
     *
     * @param data Samples, or nullptr for silence.
     * @param length Number of samples.
     */
    void set_source(const real_type* data, uint32_t length) noexcept;

    /**
     * @brief Set the read position.
     *
     * The position, in source samples, is where the next hop is read: the
     * centre of the next analysis window. It then moves at rate source
     * samples per output sample until the next call, so the caller can set it
     * once per block or once per hop.
     *
     * @param position Position in source samples.
     * @param rate Source samples per output sample (1 = real time, 0 =
     * frozen, 0.1 = ten times slower).
     */
    void set_position(double position, double rate = 0.0) noexcept;

    /**
     * @brief Position, in source samples, where the next hop will be read.
     */
    double get_position() const noexcept;

    /**
     * @brief Make the reads wrap inside [start, end), in source samples.
     * Positions outside the range are wrapped into it too.
     */
    void set_loop(double start, double end) noexcept;

    /**
     * @brief Stop wrapping the reads.
     */
    void clear_loop() noexcept;

    // Parameters // == == == == == == == == == == == == == == == == == == == =

    /**
     * @brief Select an FFT size of the resources. It takes effect at the next
     * hop boundary, as a restart() there.
     */
    void set_fft_index(uint32_t index) noexcept;

    /**
     * @brief FFT size index requested with set_fft_index().
     */
    inline uint32_t get_fft_index() const noexcept
    {
        return pending_fft_index;
    }

    /**
     * @brief FFT size of the frames now being output.
     */
    inline uint32_t get_fft_size() const noexcept
    {
        return resources.get_fft_size(fft_index);
    }

    /**
     * @brief Hop of the frames now being output (half the FFT size).
     */
    inline uint32_t get_hopsize() const noexcept
    {
        return get_fft_size() / 2;
    }

    /**
     * @brief Output delay, in samples, of the source at the position (one
     * hop of the current FFT size).
     */
    inline uint32_t get_latency() const noexcept
    {
        return get_hopsize();
    }

    /**
     * @param amt Amount of phase randomization, clamped to [0, 1].
     */
    void set_phase_randomization_amount(real_type amt) noexcept;

    inline real_type get_phase_randomization_amount() const noexcept
    {
        return phase_rand_amt;
    }

    /**
     * @brief Restart the phase randomization sequence.
     */
    void set_seed(uint32_t seed) noexcept;

    /**
     * @brief Set the spectral hook, or nullptr to remove it.
     */
    void set_spectral_hook(SpectralHook hook, void* user) noexcept;

    // Processing // == == == == == == == == == == == == == == == == == == == =

    /**
     * @brief Start clean at the current position: on a note start or a jump.
     *
     * At the next process() the whole window is read from the source at the
     * position and the old overlap is dropped. The first hop comes out at
     * full level, with no silence or fade in.
     *
     * @param start_offset Samples of the first hop to skip, to stagger the
     * frames of instances started together. Clamped to hop - 1.
     */
    void restart(uint32_t start_offset = 0) noexcept;

    /**
     * @brief Write n samples to output.
     */
    void process(real_type* output, uint32_t n) noexcept;

    /**
     * @brief Clear the window history and overlap and restart at the next
     * process(). The source, position, loop and parameters are kept.
     */
    void reset() noexcept;

  private:
    /**
     * @brief Read the whole window at the position and build the first hop.
     */
    void start_frames() noexcept;

    /**
     * @brief Slide the window by one hop and build the next hop.
     */
    void next_hop() noexcept;

    /**
     * @brief Slide by one hop, read the new hop at x and synthesize.
     *
     * @param x Position of the output hop.
     */
    void slide_and_synthesize(double x) noexcept;

    /**
     * @brief Window, FFT, hook, random phase, IFFT and window the history
     * into frame.
     */
    void synthesize_frame() noexcept;

    /**
     * @brief Source sample at a position, interpolated and wrapped.
     */
    real_type sample_at(double x) const noexcept;

    /**
     * @brief Wrap a position into the loop, if one is set.
     */
    double wrap(double x) const noexcept;

    /**
     * @brief Source sample at an integer index, 0 outside the source.
     */
    inline real_type sample(long long index) const noexcept
    {
        return index >= 0 && index < static_cast<long long>(source_len) ? source[index] : 0.0f;
    }

    // Attributes // == == == == == == == == == == == == == == == == == == == =

    const PaulStretchResources& resources;

    // Source view
    const real_type* source = nullptr;
    uint32_t source_len = 0;

    // Read position: position + rate * elapsed
    double position = 0.0;
    double rate = 0.0;
    double elapsed = 0.0;

    bool loop_on = false;
    double loop_start = 0.0;
    double loop_end = 0.0;

    uint32_t fft_index = 0;
    uint32_t pending_fft_index = 0;
    real_type phase_rand_amt = 1.0f;
    FastRandom rng;
    SpectralHook hook = nullptr;
    void* hook_user = nullptr;

    bool needs_restart = true;
    uint32_t restart_offset = 0;
    // Index in the current output hop
    uint32_t hop_pos = 0;

    // Analysis window content (FFT size)
    AudioBuffer history;
    // Second half of the last frame (hop)
    AudioBuffer tail;
    // Current output hop
    AudioBuffer out_hop;
    // Frame being synthesized (FFT size)
    AudioBuffer frame;
    AudioBuffer spectrum;
    AudioBuffer hook_scratch;
    AudioBuffer work;
};

} // namespace audio_toolbox
