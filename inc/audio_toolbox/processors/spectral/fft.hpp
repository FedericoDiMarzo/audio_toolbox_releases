#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <cstring>

#include "audio_toolbox/core/audio_buffer.hpp"
#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/math/math.hpp"
#include "audio_toolbox/static/constexpr.hpp"
#include "audio_toolbox/static/macros.hpp"
#include "audio_toolbox/static/templates_utilities.hpp"

#if AT_FFT_IMPLEMENTATION == 0
    #include <pffft/pffft.h>
#elif AT_FFT_IMPLEMENTATION == 1
    #include <arm/cmsis_fft/arm_math.h>
#else
    #error "No FFT implementation selected set -DAT_FFT_IMPLEMENTATION=<pffft=0|arm_cmsis=1>"
#endif

namespace audio_toolbox
{

/**
 * @brief Performs a Fast Fourier transform (FFT) on a signal and
 * its inverse (IFFT).
 *
 * Every backend uses the same spectrum layout: N_FREQS bins of interleaved
 * (real, imaginary) pairs, from DC (bin 0) to Nyquist (bin N_FREQS - 1), whose
 * imaginary parts are zero. The forward transform is unnormalized
 * (X[k] = sum_n x[n] e^{-2 pi i k n / FFT_SIZE}) and the inverse scales by
 * 1 / FFT_SIZE, so process_inverse() inverts process().
 *
 * Each instance owns its scratch, so separate instances never share state.
 * The process() and process_inverse() overloads without a work argument use
 * that scratch: they are not safe to call concurrently on the same instance.
 * To share one FFT between threads, use the const overloads taking a
 * caller-provided scratch of get_work_size() floats.
 */
class FFT
{
    // Attributes // == == == == == == == == == == == == == == == == == == == ==

    uint32_t fft_size;

    // Construction // == == == == == == == == == == == == == == == == == == == ==

  public:
    AT_DISABLE_COPY_AND_MOVE_M(FFT);

    /**
     * @brief Smallest supported FFT size: pffft needs real FFT sizes that
     * are multiples of 32, and CMSIS starts at 32.
     */
    static constexpr uint32_t MIN_FFT_SIZE = 32;

    /**
     * @param fft_size FFT size, a power of two, at least MIN_FFT_SIZE.
     */
    FFT(uint32_t fft_size);
    ~FFT();

    // Getters // == == == == == == == == == == == == == == == == == == == == ==

    inline uint32_t get_fft_size() const noexcept
    {
        return fft_size;
    }

    inline uint32_t get_n_freqs() const noexcept
    {
        return (fft_size / 2) + 1;
    }

    /**
     * @brief Compute the FFT of the input signal.
     *
     * Uses the scratch of this instance: not safe to call concurrently on
     * the same instance (use the overload taking a work buffer instead).
     *
     * @note Input and output can alias.
     * @param input Input signal (FFT_SIZE).
     * @param output Output signal (N_FREQS, 2).
     */
    void process(const real_type* input, real_type* output) noexcept;

    /**
     * @brief Compute the IFFT of the input signal.
     *
     * Uses the scratch of this instance: not safe to call concurrently on
     * the same instance (use the overload taking a work buffer instead).
     *
     * @note Input and output can alias.
     * @param input Input signal (N_FREQS, 2).
     * @param output Output signal (FFT_SIZE).
     */
    void process_inverse(const real_type* input, real_type* output) noexcept;

    /**
     * @brief Number of scratch floats that process() and process_inverse()
     * need when the caller provides the scratch.
     */
    uint32_t get_work_size() const noexcept;

    /**
     * @brief Compute the FFT using caller-owned scratch.
     *
     * Several threads can share one FFT this way, each with its own scratch.
     *
     * @note Input and output can alias. All the buffers must be 16-byte
     * aligned (as AudioBuffer is).
     * @param input Input signal (FFT_SIZE).
     * @param output Output signal (N_FREQS, 2).
     * @param work Scratch of get_work_size() floats.
     */
    void process(const real_type* input, real_type* output, real_type* work) const noexcept;

    /**
     * @brief Compute the IFFT using caller-owned scratch.
     *
     * @note Input and output can alias. All the buffers must be 16-byte
     * aligned (as AudioBuffer is).
     * @param input Input signal (N_FREQS, 2).
     * @param output Output signal (FFT_SIZE).
     * @param work Scratch of get_work_size() floats.
     */
    void process_inverse(const real_type* input, real_type* output, real_type* work) const noexcept;

    // Type-dependent attributes // == == == == == == == == == == == == == == ==

  private:
    /**
     * @brief Floats of one scratch region, rounded up to keep the next region
     * aligned.
     */
    inline uint32_t get_work_stride() const noexcept
    {
        return (2 * get_n_freqs() + 15u) & ~15u;
    }

#if AT_FFT_IMPLEMENTATION == 0
    PFFFT_Setup* pffft_setup;
#elif AT_FFT_IMPLEMENTATION == 1
    arm_rfft_fast_instance_f32 arm_rfft_instance;
#endif
    // Scratch of the overloads without a work argument
    AudioBuffer work_buffer{ get_work_size() };
    // == == == == == == == == == == == == == == == == == == == == == == == == ==
};

} // namespace audio_toolbox
