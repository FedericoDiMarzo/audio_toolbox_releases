#include <algorithm>
#include <cmath>
#include <map>

#include "test_utilities.hpp"

using namespace audio_toolbox;

#if AT_ENABLE_EFFICIENT_RAND == 0
class RandomTest : public ::testing::Test
{
  protected:
    void SetUp() override {}

    void TearDown() override {}

    uint64_t seed = 0;
    std::default_random_engine& gen = get_random_generator();
};

TEST_F(RandomTest, SetRandomSeed)
{
    set_random_seed(seed);
    int x = gen();
    set_random_seed(seed);
    int y = gen();
    EXPECT_EQ(x, y);
}

#else
class RandomTest : public ::testing::Test
{
  protected:
    void SetUp() override {}

    void TearDown() override {}

    uint64_t seed = 10;
};

TEST_F(RandomTest, SetRandomSeed)
{
    set_random_seed(seed);
    int x = get_random_int(0, 100);
    set_random_seed(seed);
    int y = get_random_int(0, 100);
    EXPECT_EQ(x, y);
}

#endif // AT_ENABLE_EFFICIENT_RAND

// The tests below run in whichever random mode is built

TEST(GlobalRandomTest, RealIsInHalfOpenRange)
{
    set_random_seed(1);
    real_type lo = 1.0f, hi = 0.0f;
    for (int i = 0; i < 100000; i++)
    {
        real_type x = get_random_real(0.0f, 1.0f);
        ASSERT_GE(x, 0.0f);
        ASSERT_LT(x, 1.0f);
        lo = std::min(lo, x);
        hi = std::max(hi, x);
    }
    // The whole range is covered
    EXPECT_LT(lo, 0.01f);
    EXPECT_GT(hi, 0.99f);

    for (int i = 0; i < 1000; i++)
    {
        real_type x = get_random_real(-3.0f, 5.0f);
        ASSERT_GE(x, -3.0f);
        ASSERT_LT(x, 5.0f);
    }
}

TEST(GlobalRandomTest, IntIsInClosedRangeAndHitsBothEnds)
{
    set_random_seed(2);
    std::vector<int> counts(7, 0);
    for (int i = 0; i < 7000; i++)
    {
        int32_t x = get_random_int(-3, 3);
        ASSERT_GE(x, -3);
        ASSERT_LE(x, 3);
        counts[x + 3]++;
    }
    for (int c : counts)
    {
        EXPECT_GT(c, 800);
        EXPECT_LT(c, 1200);
    }
    EXPECT_EQ(get_random_int(4, 4), 4);
}

TEST(GlobalRandomTest, SeedIsReproducibleAndFast)
{
    // A huge seed must not loop seed times
    for (uint64_t seed : { uint64_t{ 0 }, uint64_t{ 10 }, uint64_t{ 1 } << 40, ~uint64_t{ 0 } })
    {
        set_random_seed(seed);
        real_type a = get_random_real(0.0f, 1.0f);
        int32_t b = get_random_int(0, 1000000);
        set_random_seed(seed);
        EXPECT_EQ(a, get_random_real(0.0f, 1.0f));
        EXPECT_EQ(b, get_random_int(0, 1000000));
    }
    set_random_seed(10);
    int32_t x = get_random_int(0, 1000000);
    set_random_seed(11);
    EXPECT_NE(x, get_random_int(0, 1000000));
}

TEST(GlobalRandomTest, PermutationIsAPermutation)
{
    set_random_seed(3);
    for (uint32_t n : { 0u, 1u, 2u, 5u, 64u, 1000u })
    {
        std::vector<uint32_t> perm = compute_random_permutation(n);
        ASSERT_EQ(perm.size(), n);
        std::vector<uint32_t> sorted(perm);
        std::sort(sorted.begin(), sorted.end());
        for (uint32_t i = 0; i < n; i++)
        {
            ASSERT_EQ(sorted[i], i);
        }
    }
}

TEST(GlobalRandomTest, PermutationIsUniform)
{
    // All 6 orderings of 3 elements are equally likely. The naive shuffle
    // (swap each element with any other) gives 4:5:5:4:4:5 odds.
    set_random_seed(4);
    constexpr int N_RUNS = 60000;
    std::map<std::vector<uint32_t>, int> counts;
    for (int i = 0; i < N_RUNS; i++)
    {
        counts[compute_random_permutation(3)]++;
    }
    ASSERT_EQ(counts.size(), 6u);
    for (const auto& [perm, c] : counts)
    {
        EXPECT_NEAR(c, N_RUNS / 6, 400);
    }
}

TEST(GlobalRandomTest, WhiteNoiseIsGaussian)
{
    set_random_seed(5);
    WhiteNoiseGen gen;
    constexpr uint32_t N = 100001; // odd, to cover the last single sample
    std::vector<real_type> noise(N, 100.0f);
    gen.process(noise.data(), N, 2.0f);

    double mean = 0.0, var = 0.0;
    int beyond_one_std = 0;
    for (real_type x : noise)
    {
        mean += x;
        if (std::abs(x) > 2.0f)
            beyond_one_std++;
    }
    mean /= N;
    for (real_type x : noise)
    {
        var += (x - mean) * (x - mean);
    }
    var /= N;
    EXPECT_NEAR(mean, 0.0, 0.05);
    EXPECT_NEAR(std::sqrt(var), 2.0, 0.05);
    // About 31.7% of a Gaussian lies beyond one standard deviation
    EXPECT_NEAR(static_cast<double>(beyond_one_std) / N, 0.317, 0.01);
}

TEST(FastRandomTest, SeedRestartsTheSequence)
{
    FastRandom a(42), b(42), c(43);
    uint32_t x = a.next_u32();
    EXPECT_EQ(x, b.next_u32());
    EXPECT_NE(x, c.next_u32());
    a.set_seed(42);
    EXPECT_EQ(x, a.next_u32());
    for (int i = 0; i < 1000; i++)
    {
        real_type r = a.next_real();
        EXPECT_GE(r, 0.0f);
        EXPECT_LT(r, 1.0f);
    }
}

TEST(RandomizePhaseTest, KeepsMagnitudesAndRealDCAndNyquist)
{
    constexpr uint32_t N_FREQS = 9;
    std::vector<real_type> spec(2 * N_FREQS), ref;
    for (uint32_t i = 0; i < 2 * N_FREQS; i++)
    {
        spec[i] = 0.1f * (static_cast<real_type>(i) - 7.0f);
    }
    spec[1] = 0.0f;
    spec[2 * N_FREQS - 1] = 0.0f;
    ref = spec;

#if AT_ENABLE_APPROX_MATH == 1
    // fast_sinfull/fast_cosfull are off by up to ~4e-5, so each rotation can
    // scale the magnitude by about 1e-4 and the error compounds over the runs
    const real_type tol = 2e-3f;
#else
    const real_type tol = 1e-5f;
#endif
    FastRandom rng(3);
    for (int run = 0; run < 20; run++)
    {
        randomize_phase(spec.data(), N_FREQS, 1.0f, rng);
        EXPECT_EQ(spec[1], 0.0f);
        EXPECT_EQ(spec[2 * N_FREQS - 1], 0.0f);
        for (uint32_t i = 0; i < N_FREQS; i++)
        {
            EXPECT_NEAR(std::hypot(spec[2 * i], spec[2 * i + 1]), std::hypot(ref[2 * i], ref[2 * i + 1]), tol)
                << "bin " << i;
        }
    }

    // No randomization leaves the spectrum untouched
    std::vector<real_type> same(ref);
    randomize_phase(same.data(), N_FREQS, 0.0f, rng);
    EXPECT_EQ(same, ref);
}

namespace
{

/**
 * @brief Seed the calling thread's global generator and draw n values.
 */
std::vector<real_type> draw_sequence(uint64_t seed, uint32_t n)
{
    set_random_seed(seed);
    std::vector<real_type> seq(n);
    for (auto& x : seq)
    {
        x = get_random_real(0.0f, 1.0f);
    }
    return seq;
}

} // namespace

TEST(GlobalRandomTest, ThreadsHaveIndependentGenerators)
{
    constexpr uint32_t N = 200000;
    const std::vector<real_type> ref_a = draw_sequence(11, N);
    const std::vector<real_type> ref_b = draw_sequence(12, N);

    // Concurrent use of the global API: each thread must get its own
    // sequence, unaffected by the other thread
    std::vector<real_type> a, b;
    std::thread ta([&a]() { a = draw_sequence(11, N); });
    std::thread tb([&b]() { b = draw_sequence(12, N); });
    ta.join();
    tb.join();
    EXPECT_EQ(a, ref_a);
    EXPECT_EQ(b, ref_b);
}

TEST(GlobalRandomTest, SeedOnlyAffectsTheCallingThread)
{
    auto first_draw_on_new_thread = []()
    {
        real_type x = 0.0f;
        std::thread t([&x]() { x = get_random_real(0.0f, 1.0f); });
        t.join();
        return x;
    };

    set_random_seed(123);
    real_type x = first_draw_on_new_thread();
    set_random_seed(456);
    real_type y = first_draw_on_new_thread();
    EXPECT_EQ(x, y);
}
