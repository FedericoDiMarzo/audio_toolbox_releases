#include "audio_toolbox/processors/spectral/fft.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

namespace
{

constexpr uint32_t FFT_SIZE = 256;
constexpr uint32_t N_FREQS = FFT_SIZE / 2 + 1;
constexpr int N_ROUNDS = 2000;

/**
 * @brief Run N_ROUNDS forward and inverse transforms with the overloads that
 * use the instance's own scratch, and return the last spectrum.
 */
std::vector<real_type> run_rounds(FFT& fft, const AudioBuffer& input)
{
    AudioBuffer spec(2 * N_FREQS), out(FFT_SIZE);
    for (int r = 0; r < N_ROUNDS; r++)
    {
        fft.process(input.get_read_ptr(), spec.get_write_ptr());
        fft.process_inverse(spec.get_read_ptr(), out.get_write_ptr());
    }
    return std::vector<real_type>(spec.get_read_ptr(), spec.get_read_ptr() + 2 * N_FREQS);
}

} // namespace

TEST(FFTThreadingTest, InstancesAreIndependentAcrossThreads)
{
    AudioBuffer in_a(FFT_SIZE), in_b(FFT_SIZE);
    for (uint32_t i = 0; i < FFT_SIZE; i++)
    {
        in_a[i] = static_cast<real_type>(i % 7) - 3.0f;
        in_b[i] = static_cast<real_type>(i % 5) * 0.5f;
    }

    FFT ref_fft(FFT_SIZE);
    const std::vector<real_type> ref_a = run_rounds(ref_fft, in_a);
    const std::vector<real_type> ref_b = run_rounds(ref_fft, in_b);

    // One instance per thread, each using its internal scratch
    FFT fft_a(FFT_SIZE), fft_b(FFT_SIZE);
    std::vector<real_type> a, b;
    std::thread ta([&]() { a = run_rounds(fft_a, in_a); });
    std::thread tb([&]() { b = run_rounds(fft_b, in_b); });
    ta.join();
    tb.join();
    EXPECT_EQ(a, ref_a);
    EXPECT_EQ(b, ref_b);
}
