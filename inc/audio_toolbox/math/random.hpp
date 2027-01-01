#pragma once

#include <cstdint>
#include <random>
#include <vector>

#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/static/macros.hpp"
#include "audio_toolbox/static/templates_utilities.hpp"

namespace audio_toolbox
{

/**
 * @file
 * The free functions below (set_random_seed(), get_random_real(),
 * get_random_int(), compute_random_permutation(), randomize_phase() without a
 * generator and WhiteNoiseGen) draw from a global generator that is
 * thread_local: each thread has its own, so concurrent use from several
 * threads is not a data race, and set_random_seed() seeds only the generator
 * of the calling thread. A new thread starts from the default seed.
 *
 * For the audio thread prefer FastRandom, owned by the caller: it is cheap,
 * seedable per instance and independent of the thread it runs on.
 */

#if AT_ENABLE_EFFICIENT_RAND == 0

/**
 * @brief Get the random generator object of the calling thread.
 *
 * @note The same thread_local generator is returned each time on a thread;
 * each thread has its own.
 * @return Random generator.
 */
std::default_random_engine& get_random_generator();

#endif

/**
 * @brief Set the random seed of the calling thread's global generator.
 *
 * Equal seeds give equal sequences. Constant time in both random modes.
 *
 * @param seed New random seed.
 */
void set_random_seed(uint64_t seed);
/**
 * @brief Compute a random permutation of integers.
 *
 * @param n Number of integers to permute.
 * @return Random permutation.
 */
std::vector<uint32_t> compute_random_permutation(uint32_t n);

/**
 * @brief Get a random real number in the range [min, max).
 *
 * @param min Minimum value.
 * @param max Maximum value.
 * @return Random real number.
 */
real_type get_random_real(real_type min, real_type max);

/**
 * @brief Get a random integer in the range [min, max].
 *
 * @param min Minimum value.
 * @param max Maximum value.
 * @return Random integer.
 */
int32_t get_random_int(int32_t min, int32_t max);

/**
 * @brief Small xorshift32 generator, one per owner.
 *
 * Cheap, seedable and real-time safe: no shared state, no allocation.
 */
class FastRandom
{
    uint32_t state;

  public:
    /**
     * @param seed Initial seed. Zero is replaced by a fixed non-zero value.
     */
    explicit FastRandom(uint32_t seed = 1) noexcept
    {
        set_seed(seed);
    }

    /**
     * @brief Restart the sequence from a seed.
     *
     * @param seed New seed. Zero is replaced by a fixed non-zero value.
     */
    inline void set_seed(uint32_t seed) noexcept
    {
        state = seed != 0 ? seed : 0x9e3779b9u;
    }

    /**
     * @brief Next 32 random bits.
     */
    inline uint32_t next_u32() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    /**
     * @brief Next random real number in the range [0, 1).
     */
    inline real_type next_real() noexcept
    {
        return static_cast<real_type>(next_u32() >> 8) * (1.0f / 16777216.0f);
    }
};

/**
 * @brief Randomize the phase of the input buffer.
 *
 * Bins 1 to n_freqs - 2 are rotated by a random angle in [0, 2 pi amt). DC
 * (bin 0) and Nyquist (bin n_freqs - 1) are real in a real FFT: they keep
 * their magnitude, and their phase becomes 0 or pi, the nearer of the two to
 * the rotated phase.
 *
 * @note Uses the calling thread's global random generator. Prefer the
 * FastRandom overload on the audio thread.
 * @param input Input buffer (n_freqs, 2).
 * @param n_freqs Number of complex frequencies.
 * @param amt Amount of phase randomization in the range [0, 1].
 */
void randomize_phase(real_type* input, uint32_t n_freqs, real_type amt = 1.0f) noexcept;

/**
 * @brief Randomize the phase of the input buffer with a given generator.
 *
 * Same as randomize_phase(real_type*, uint32_t, real_type), but real-time
 * safe: it draws from rng only.
 *
 * @param input Input buffer (n_freqs, 2).
 * @param n_freqs Number of complex frequencies.
 * @param amt Amount of phase randomization in the range [0, 1].
 * @param rng Random generator.
 */
void randomize_phase(real_type* input, uint32_t n_freqs, real_type amt, FastRandom& rng) noexcept;

/**
 * @brief Gaussian white noise generator.
 *
 * Draws from the calling thread's global random generator. The samples are
 * normally distributed with zero mean in both random modes:
 * std::normal_distribution by default, Marsaglia's polar method with
 * AT_ENABLE_EFFICIENT_RAND.
 */
class WhiteNoiseGen
{
  public:
    AT_DISABLE_COPY_AND_MOVE_M(WhiteNoiseGen);

    /**
     * @brief Construct a new White Noise Gen object.
     */
    WhiteNoiseGen()
        : distribution(0.0f, 1.0f){};

    /**
     * @brief Generate white noise in the buffer.
     *
     * @param output Buffer to fill with white noise.
     * @param len Length of the buffer.
     * @param std Standard deviation of the Gaussian white noise.
     */
    void process(real_type* output, uint32_t len, real_type std = 1.0f) noexcept;

  private:
    /**
     * @brief Gaussian distribution used to generate white noise.
     */
    std::normal_distribution<real_type> distribution;
};

} // namespace audio_toolbox
