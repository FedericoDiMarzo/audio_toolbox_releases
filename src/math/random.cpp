#include "audio_toolbox/math/random.hpp"

#include <algorithm>
#include <cmath>

#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/math/math.hpp"

#if AT_ENABLE_EFFICIENT_RAND == 0

void audio_toolbox::set_random_seed(uint64_t seed)
{
    get_random_generator().seed(seed);
}

std::default_random_engine& audio_toolbox::get_random_generator()
{
    // One per thread: concurrent callers don't race on the engine state
    thread_local std::default_random_engine rand_gen;
    return rand_gen;
}

real_type audio_toolbox::get_random_real(real_type min, real_type max)
{
    std::uniform_real_distribution<real_type> distribution(min, max);
    return distribution(get_random_generator());
}

int32_t audio_toolbox::get_random_int(int32_t min, int32_t max)
{
    std::uniform_int_distribution<int32_t> distribution(min, max);
    return distribution(get_random_generator());
}

std::vector<uint32_t> audio_toolbox::compute_random_permutation(uint32_t n)
{
    std::vector<uint32_t> seq = create_int_range(0u, n);
    auto& gen = get_random_generator();
    std::shuffle(seq.begin(), seq.end(), gen);
    return seq;
}

void audio_toolbox::WhiteNoiseGen::process(real_type* output, uint32_t len, real_type std) noexcept
{
    auto& gen = get_random_generator();
    for (uint32_t i = 0; i < len; i++)
    {
        output[i] = distribution(gen) * std;
    }
}


#else

namespace
{

constexpr uint32_t X1_START = 0x67452301u;
constexpr uint32_t X2_START = 0xefcdab89u;

// Unsigned so that the additions wrap instead of overflowing. One per
// thread: concurrent callers don't race on the state
thread_local uint32_t g_x1 = X1_START;
thread_local uint32_t g_x2 = X2_START;

uint32_t next_u32() noexcept
{
    g_x1 ^= g_x2;
    g_x2 += g_x1;
    return g_x2;
}

/**
 * @brief Random real number in [0, 1).
 *
 * The top 24 bits fill the float mantissa exactly, so the result never
 * rounds up to 1.
 */
real_type sample_uniform_distribution() noexcept
{
    return static_cast<real_type>(next_u32() >> 8) * (1.0f / 16777216.0f);
}

/**
 * @brief Unbiased random integer in [0, range), Lemire's method.
 *
 * @param range Number of possible values, zero meaning 2^32.
 */
uint32_t sample_bounded(uint32_t range) noexcept
{
    if (range == 0)
        return next_u32();

    uint64_t m = static_cast<uint64_t>(next_u32()) * range;
    uint32_t low = static_cast<uint32_t>(m);
    if (low < range)
    {
        const uint32_t threshold = (0u - range) % range;
        while (low < threshold)
        {
            m = static_cast<uint64_t>(next_u32()) * range;
            low = static_cast<uint32_t>(m);
        }
    }
    return static_cast<uint32_t>(m >> 32);
}

/**
 * @brief SplitMix64 finalizer, used to spread a seed over the state.
 */
uint64_t mix_seed(uint64_t z) noexcept
{
    z += 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

} // namespace

void audio_toolbox::set_random_seed(uint64_t seed)
{
    const uint64_t z = mix_seed(seed);
    g_x1 = static_cast<uint32_t>(z);
    g_x2 = static_cast<uint32_t>(z >> 32);
    // The all-zero state is a fixed point
    if (g_x1 == 0 && g_x2 == 0)
    {
        g_x1 = X1_START;
        g_x2 = X2_START;
    }
}

real_type audio_toolbox::get_random_real(real_type min, real_type max)
{
    real_type x = sample_uniform_distribution();
    // Map to [min, max)
    return x * (max - min) + min;
}

int32_t audio_toolbox::get_random_int(int32_t min, int32_t max)
{
    const uint32_t range = static_cast<uint32_t>(max) - static_cast<uint32_t>(min) + 1u;
    return static_cast<int32_t>(static_cast<uint32_t>(min) + sample_bounded(range));
}

std::vector<uint32_t> audio_toolbox::compute_random_permutation(uint32_t n)
{
    auto seq = create_int_range<uint32_t>(0, n);
    // Fisher-Yates: swap each element with one at or before it
    for (uint32_t i = n; i > 1; --i)
    {
        uint32_t j = sample_bounded(i);
        std::swap(seq[i - 1], seq[j]);
    }
    return seq;
}

void audio_toolbox::WhiteNoiseGen::process(real_type* output, uint32_t len, real_type std) noexcept
{
    // Marsaglia's polar method: two Gaussian samples per accepted pair,
    // without trigonometric functions
    uint32_t i = 0;
    while (i < len)
    {
        real_type u, v, s;
        do
        {
            u = 2.0f * sample_uniform_distribution() - 1.0f;
            v = 2.0f * sample_uniform_distribution() - 1.0f;
            s = u * u + v * v;
        } while (s >= 1.0f || s == 0.0f);

        const real_type scale = std * std::sqrt(-2.0f * std::log(s) / s);
        output[i++] = u * scale;
        if (i < len)
            output[i++] = v * scale;
    }
}

#endif

namespace
{

/**
 * @brief Shared body of the randomize_phase overloads.
 *
 * @param draw Returns a random real number in [0, 1).
 */
template <typename DRAW>
void randomize_phase_imp(real_type* input, uint32_t n_freqs, real_type amt, DRAW&& draw) noexcept
{
    if (amt <= 0.0f || n_freqs == 0)
        return;

    const real_type max_angle = 2.0f * static_cast<real_type>(M_PI) * std::min(amt, 1.0f);
    for (uint32_t i = 0; i < n_freqs; i++)
    {
        real_type re = input[2 * i];
        real_type im = input[2 * i + 1];

        // draw a random phase
        real_type phase_rand = draw() * max_angle;
        real_type c = audio_toolbox::compute_cos(phase_rand);

        if (i == 0 || i == n_freqs - 1)
        {
            // DC and Nyquist must stay real: keep the magnitude and snap the
            // rotated phase to 0 or pi
            real_type mag = std::abs(re);
            input[2 * i] = (re * c) < 0.0f ? -mag : mag;
            input[2 * i + 1] = 0.0f;
            continue;
        }

        real_type s = audio_toolbox::compute_sin(phase_rand);

        // We multiply by exp(j * phase_rand)
        input[2 * i] = re * c - im * s;
        input[2 * i + 1] = re * s + im * c;
    }
}

} // namespace

void audio_toolbox::randomize_phase(real_type* input, uint32_t n_freqs, real_type amt) noexcept
{
    randomize_phase_imp(input, n_freqs, amt, []() { return get_random_real(0.0f, 1.0f); });
}

void audio_toolbox::randomize_phase(real_type* input, uint32_t n_freqs, real_type amt, FastRandom& rng) noexcept
{
    randomize_phase_imp(input, n_freqs, amt, [&rng]() { return rng.next_real(); });
}
