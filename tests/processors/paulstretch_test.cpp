#include "audio_toolbox/processors/spectral/paulstretch.hpp"

#include <cmath>
#include <limits>
#include <vector>

#include "audio_toolbox/core/audio_buffer.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t SAMPLE_RATE = 16000;
constexpr uint32_t SOURCE_LEN = 4 * SAMPLE_RATE;
constexpr uint32_t BLOCK = 256;
const std::vector<uint32_t> FFT_SIZES = { 512, 1024, 2048, 4096 };

real_type rms(const real_type* x, uint32_t n)
{
    double acc = 0.0;
    for (uint32_t i = 0; i < n; i++)
    {
        acc += static_cast<double>(x[i]) * x[i];
    }
    return static_cast<real_type>(std::sqrt(acc / n));
}

/**
 * @brief Render n samples in blocks of BLOCK.
 */
std::vector<real_type> render(PaulStretch& ps, uint32_t n)
{
    std::vector<real_type> out(n, 0.0f);
    for (uint32_t i = 0; i < n; i += BLOCK)
    {
        ps.process(out.data() + i, std::min(BLOCK, n - i));
    }
    return out;
}

} // namespace

class PaulStretchTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        set_random_seed(1);
        WhiteNoiseGen noise_gen;
        noise_gen.process(noise.data(), SOURCE_LEN, 0.25f);
    }

    PaulStretchResources resources{ FFT_SIZES };
    std::vector<real_type> noise = std::vector<real_type>(SOURCE_LEN);
};

// Resources // == == == == == == == == == == == == == == == == == == == == == =

TEST_F(PaulStretchTest, ResourcesRejectBadSizes)
{
    EXPECT_THROW(PaulStretchResources({}), std::invalid_argument);
    EXPECT_THROW(PaulStretchResources({ 1000 }), std::invalid_argument);
    EXPECT_THROW(PaulStretchResources({ 2 }), std::invalid_argument);
    EXPECT_THROW(PaulStretchResources({ 16 }), std::invalid_argument);
    EXPECT_NO_THROW(PaulStretchResources({ 32 }));
    EXPECT_EQ(resources.get_num_sizes(), FFT_SIZES.size());
    EXPECT_EQ(resources.get_max_fft_size(), 4096u);
}

// Identity // == == == == == == == == == == == == == == == == == == == == == =

TEST_F(PaulStretchTest, IdentityWithoutRandomPhaseAtRealTime)
{
    for (uint32_t k = 0; k < FFT_SIZES.size(); k++)
    {
        PaulStretch ps{ resources };
        ps.set_fft_index(k);
        ps.set_source(noise.data(), SOURCE_LEN);
        ps.set_phase_randomization_amount(0.0f);
        ps.set_position(0.0, 1.0);
        const uint32_t n = SAMPLE_RATE;
        auto out = render(ps, n);
        // Delayed by the latency, silence before the start of the source
        const uint32_t latency = ps.get_latency();
        EXPECT_EQ(latency, FFT_SIZES[k] / 2);
        expect_all_near(std::vector<real_type>(latency, 0.0f).data(), out.data(), latency, 1e-4f);
        expect_all_near(noise.data(), out.data() + latency, n - latency, 1e-4f);
    }
}

TEST_F(PaulStretchTest, IdentityFromAnOffsetPosition)
{
    PaulStretch ps{ resources };
    ps.set_fft_index(1);
    ps.set_source(noise.data(), SOURCE_LEN);
    ps.set_phase_randomization_amount(0.0f);
    const uint32_t start = 12345;
    ps.set_position(start, 1.0);
    const uint32_t n = SAMPLE_RATE;
    auto out = render(ps, n);
    expect_all_near(noise.data() + start - ps.get_latency(), out.data(), n, 1e-4f);
}

// Continuity // == == == == == == == == == == == == == == == == == == == == ==

/**
 * @brief RMS in 10 ms windows never dips far below the mean, and the envelope
 * averaged by position in the hop is flat (no dips at hop boundaries).
 */
void expect_continuous(const std::vector<real_type>& out,
                       uint32_t skip,
                       uint32_t hop,
                       real_type min_ratio,
                       bool check_windows,
                       const std::string& what)
{
    const uint32_t n = static_cast<uint32_t>(out.size()) - skip;
    const real_type* y = out.data() + skip;
    const real_type mean = rms(y, n);
    ASSERT_GT(mean, 1e-3f) << what;

    if (check_windows)
    {
        const uint32_t win = SAMPLE_RATE / 100;
        for (uint32_t i = 0; i + win <= n; i += win)
        {
            EXPECT_GT(rms(y + i, win), min_ratio * mean) << what << " at " << skip + i;
        }
    }

    // Envelope folded on the hop, in 16 bins
    constexpr uint32_t BINS = 16;
    std::vector<double> power(BINS, 0.0);
    std::vector<uint32_t> count(BINS, 0);
    for (uint32_t i = 0; i < n; i++)
    {
        const uint32_t b = ((skip + i) % hop) * BINS / hop;
        power[b] += static_cast<double>(y[i]) * y[i];
        count[b]++;
    }
    const double mean_power = static_cast<double>(mean) * mean;
    for (uint32_t b = 0; b < BINS; b++)
    {
        const double p = power[b] / count[b];
        // Within about 1.5 dB of the mean
        EXPECT_GT(p, 0.7 * mean_power) << what << " hop bin " << b;
        EXPECT_LT(p, 1.4 * mean_power) << what << " hop bin " << b;
    }
}

TEST_F(PaulStretchTest, ContinuityOnNoise)
{
    for (double speed : { 0.0, 0.1, 1.0 })
    {
        for (uint32_t k = 0; k < FFT_SIZES.size(); k++)
        {
            PaulStretch ps{ resources, 7 + k };
            ps.set_fft_index(k);
            ps.set_source(noise.data(), SOURCE_LEN);
            ps.set_phase_randomization_amount(1.0f);
            ps.set_position(SAMPLE_RATE / 2, speed);
            // Many hops, inside the source even at speed 1
            const uint32_t n = std::max<uint32_t>(2 * SAMPLE_RATE, 40 * FFT_SIZES[k]);
            auto out = render(ps, std::min<uint32_t>(n, SOURCE_LEN - SAMPLE_RATE));
            expect_continuous(out,
                              FFT_SIZES[k],
                              FFT_SIZES[k] / 2,
                              // Catches silence: a frozen small window
                              // fluctuates a lot over 10 ms, and the folded
                              // envelope checks the hop boundaries
                              0.35f,
                              true,
                              "noise speed " + std::to_string(speed) + " fft " + std::to_string(FFT_SIZES[k]));
        }
    }
}

TEST_F(PaulStretchTest, ContinuityOnSine)
{
    // With random phases two overlapping frames of a sine can cancel at any
    // single hop, as in any PaulStretch: only the average envelope is flat.
    // Enough hops for the average to settle: 800 of the largest size
    const uint32_t len = SAMPLE_RATE + 800 * 2048 + 4096;
    std::vector<real_type> long_sine(len);
    for (uint32_t i = 0; i < len; i++)
    {
        long_sine[i] = 0.5f * std::sin(2.0f * static_cast<real_type>(M_PI) * 440.0f * i / SAMPLE_RATE);
    }
    for (double speed : { 0.0, 0.1, 1.0 })
    {
        for (uint32_t k = 0; k < FFT_SIZES.size(); k++)
        {
            PaulStretch ps{ resources, 3 + k };
            ps.set_fft_index(k);
            ps.set_source(long_sine.data(), len);
            ps.set_phase_randomization_amount(1.0f);
            ps.set_position(SAMPLE_RATE / 2, speed);
            const uint32_t hop = FFT_SIZES[k] / 2;
            auto out = render(ps, 800 * hop);
            expect_continuous(out,
                              FFT_SIZES[k],
                              hop,
                              0.0f,
                              false,
                              "sine speed " + std::to_string(speed) + " fft " + std::to_string(FFT_SIZES[k]));
        }
    }
}

TEST_F(PaulStretchTest, FirstHopAtFullLevel)
{
    PaulStretch ps{ resources };
    ps.set_fft_index(2);
    ps.set_source(noise.data(), SOURCE_LEN);
    ps.set_position(SAMPLE_RATE, 0.1);
    auto out = render(ps, 20 * 1024);
    const real_type first = rms(out.data(), 1024);
    const real_type steady = rms(out.data() + 4096, 16 * 1024);
    EXPECT_GT(first, 0.6f * steady);
    EXPECT_LT(first, 1.6f * steady);
}

// Scan rate // == == == == == == == == == == == == == == == == == == == == == =

/**
 * @brief Output time of the energy centroid.
 */
double energy_centroid(const std::vector<real_type>& y)
{
    double e = 0.0, et = 0.0;
    for (uint32_t i = 0; i < y.size(); i++)
    {
        const double p = static_cast<double>(y[i]) * y[i];
        e += p;
        et += p * i;
    }
    return et / e;
}

TEST_F(PaulStretchTest, ScanRate)
{
    // Silence with a burst: it comes out at burst / rate
    std::vector<real_type> src(SOURCE_LEN, 0.0f);
    const uint32_t burst = 8000;
    std::copy(noise.begin(), noise.begin() + 200, src.begin() + burst);
    for (double rate : { 1.0, 0.5, 0.25 })
    {
        PaulStretch ps{ resources };
        ps.set_fft_index(0);
        ps.set_source(src.data(), SOURCE_LEN);
        ps.set_position(0.0, rate);
        auto out = render(ps, static_cast<uint32_t>(2 * burst / rate));
        // The window is centred on the position, then delayed by the latency
        const double expected = (burst + 100) / rate + ps.get_latency();
        EXPECT_NEAR(energy_centroid(out), expected, 512.0) << "rate " << rate;
    }
}

TEST_F(PaulStretchTest, PositionFollowsRate)
{
    PaulStretch ps{ resources };
    ps.set_source(noise.data(), SOURCE_LEN);
    ps.set_position(1000.0, 0.5);
    render(ps, 4000);
    EXPECT_DOUBLE_EQ(ps.get_position(), 3000.0);
}

// Restart // == == == == == == == == == == == == == == == == == == == == == ==

class PaulStretchBurstTest : public PaulStretchTest
{
  protected:
    void SetUp() override
    {
        PaulStretchTest::SetUp();
        // Silent except at the old spot
        std::copy(noise.begin() + old_spot, noise.begin() + old_spot + 2000, src.begin() + old_spot);
    }

    const uint32_t old_spot = 4000;
    const uint32_t new_spot = 30000;
    std::vector<real_type> src = std::vector<real_type>(SOURCE_LEN, 0.0f);
};

TEST_F(PaulStretchBurstTest, RestartDropsTheOldPosition)
{
    for (uint32_t k = 0; k < FFT_SIZES.size(); k++)
    {
        PaulStretch ps{ resources };
        ps.set_fft_index(k);
        ps.set_source(src.data(), SOURCE_LEN);
        ps.set_position(old_spot + 1000, 0.0);
        auto before = render(ps, 3 * FFT_SIZES[k]);
        ASSERT_GT(rms(before.data(), before.size()), 1e-2f);

        ps.set_position(new_spot, 0.0);
        ps.restart();
        auto after = render(ps, 3 * FFT_SIZES[k]);
        for (uint32_t i = 0; i < after.size(); i++)
        {
            ASSERT_NEAR(after[i], 0.0f, 1e-6f) << "fft " << FFT_SIZES[k] << " i = " << i;
        }
    }
}

TEST_F(PaulStretchBurstTest, RestartOffsetSkipsTheStartOfTheHop)
{
    PaulStretch a{ resources };
    PaulStretch b{ resources };
    for (auto* ps : { &a, &b })
    {
        ps->set_fft_index(1);
        ps->set_source(noise.data(), SOURCE_LEN);
        ps->set_phase_randomization_amount(0.0f);
        ps->set_position(10000.0, 1.0);
    }
    b.restart(100);
    auto ya = render(a, 4096);
    auto yb = render(b, 4096);
    // Both follow the position: the offset only moves the frame boundaries
    expect_all_near(ya.data(), yb.data(), 4096, 1e-4f);
}

TEST_F(PaulStretchBurstTest, FFTSizeChangeDropsStaleAudio)
{
    for (uint32_t from = 0; from < FFT_SIZES.size(); from++)
    {
        for (uint32_t to = 0; to < FFT_SIZES.size(); to++)
        {
            if (from == to)
            {
                continue;
            }
            PaulStretch ps{ resources };
            ps.set_fft_index(from);
            ps.set_source(src.data(), SOURCE_LEN);
            ps.set_position(old_spot + 1000, 0.0);
            render(ps, 3 * FFT_SIZES[from]);

            // The rest of the current hop still comes from the old position
            ps.set_position(new_spot, 0.0);
            ps.set_fft_index(to);
            auto out = render(ps, FFT_SIZES[from] / 2 + 3 * FFT_SIZES[to]);
            EXPECT_EQ(ps.get_fft_size(), FFT_SIZES[to]);
            for (uint32_t i = FFT_SIZES[from] / 2; i < out.size(); i++)
            {
                ASSERT_NEAR(out[i], 0.0f, 1e-6f) << FFT_SIZES[from] << " -> " << FFT_SIZES[to] << " i = " << i;
            }
        }
    }
}

// Shared source // == == == == == == == == == == == == == == == == == == == ==

TEST_F(PaulStretchTest, SharedSourceAndResources)
{
    PaulStretch a{ resources, 1 };
    PaulStretch b{ resources, 2 };
    PaulStretch solo{ resources, 1 };
    for (auto* ps : { &a, &b, &solo })
    {
        ps->set_fft_index(1);
        ps->set_source(noise.data(), SOURCE_LEN);
        ps->set_position(8000.0, 0.1);
    }
    std::vector<real_type> ya(8192), yb(8192);
    for (uint32_t i = 0; i < 8192; i += BLOCK)
    {
        a.process(ya.data() + i, BLOCK);
        b.process(yb.data() + i, BLOCK);
    }
    auto ys = render(solo, 8192);
    expect_all_near(ya.data(), ys.data(), 8192, 0.0f);

    // Independent: different seeds give uncorrelated output
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (uint32_t i = 1024; i < 8192; i++)
    {
        ab += ya[i] * yb[i];
        aa += ya[i] * ya[i];
        bb += yb[i] * yb[i];
    }
    EXPECT_LT(std::abs(ab) / std::sqrt(aa * bb), 0.3);
}

// Loop // == == == == == == == == == == == == == == == == == == == == == == ==

TEST_F(PaulStretchTest, LoopWrapsTheReads)
{
    // Loud material past the loop end must never come out
    std::vector<real_type> src(noise);
    const double a = 8000.0, b = 9000.0;
    for (uint32_t i = static_cast<uint32_t>(b); i < SOURCE_LEN; i++)
    {
        src[i] = 100.0f;
    }

    PaulStretch ps{ resources };
    ps.set_fft_index(0);
    ps.set_source(src.data(), SOURCE_LEN);
    ps.set_phase_randomization_amount(0.0f);
    ps.set_loop(a, b);
    ps.set_position(8900.0, 1.0);
    const uint32_t n = 3000;
    auto out = render(ps, n);
    for (uint32_t i = 0; i < n; i++)
    {
        const uint32_t j = static_cast<uint32_t>(a) + (8900 - ps.get_latency() - static_cast<uint32_t>(a) + i) % 1000;
        ASSERT_NEAR(out[i], src[j], 1e-4f) << "i = " << i;
    }
}

// Hook // == == == == == == == == == == == == == == == == == == == == == == ==

TEST_F(PaulStretchTest, SpectralHook)
{
    struct Calls
    {
        uint32_t n_freqs = 0;
        uint32_t fft_size = 0;
        real_type gain = 0.0f;
    };

    auto hook = [](void* user, real_type* spectrum, real_type* scratch, uint32_t n_freqs, uint32_t fft_size)
    {
        auto* calls = static_cast<Calls*>(user);
        calls->n_freqs = n_freqs;
        calls->fft_size = fft_size;
        std::fill(scratch, scratch + 2 * n_freqs, 0.0f);
        for (uint32_t i = 0; i < 2 * n_freqs; i++)
        {
            spectrum[i] *= calls->gain;
        }
    };

    for (real_type gain : { 0.0f, 2.0f })
    {
        Calls calls;
        calls.gain = gain;
        PaulStretch ps{ resources };
        ps.set_fft_index(2);
        ps.set_source(noise.data(), SOURCE_LEN);
        ps.set_phase_randomization_amount(0.0f);
        ps.set_spectral_hook(hook, &calls);
        ps.set_position(0.0, 1.0);
        auto out = render(ps, 8192);
        EXPECT_EQ(calls.fft_size, 2048u);
        EXPECT_EQ(calls.n_freqs, 1025u);
        const uint32_t latency = ps.get_latency();
        for (uint32_t i = latency; i < out.size(); i++)
        {
            ASSERT_NEAR(out[i], gain * noise[i - latency], 1e-4f) << "gain " << gain << " i = " << i;
        }
    }
}

// Edge cases // == == == == == == == == == == == == == == == == == == == == ==

TEST_F(PaulStretchTest, SilentWithoutUsableSource)
{
    std::vector<real_type> tiny(100, 0.5f);

    struct Case
    {
        const real_type* data;
        uint32_t len;
        double position;
    };

    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (Case c : {
             Case{      nullptr,          0,   0.0 },
             Case{ noise.data(), SOURCE_LEN,  1e12 },
             Case{ noise.data(), SOURCE_LEN, -1e12 },
             Case{ noise.data(), SOURCE_LEN,   nan }
    })
    {
        PaulStretch ps{ resources };
        ps.set_source(c.data, c.len);
        ps.set_position(c.position, 1.0);
        auto out = render(ps, 4096);
        for (real_type y : out)
        {
            ASSERT_EQ(y, 0.0f);
        }
    }

    // A source shorter than a hop still plays, and stays finite
    PaulStretch ps{ resources };
    ps.set_fft_index(3);
    ps.set_source(tiny.data(), tiny.size());
    ps.set_position(0.0, 0.0);
    auto out = render(ps, 8192);
    for (real_type y : out)
    {
        ASSERT_TRUE(std::isfinite(y));
    }
    EXPECT_GT(rms(out.data(), out.size()), 0.0f);
}
