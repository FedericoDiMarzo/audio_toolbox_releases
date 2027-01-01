#include <cmath>

#include "audio_toolbox/processors/spectral/fft.hpp"
#include "test_utilities.hpp"

using namespace audio_toolbox;

// 2048 is supported by every FFT backend (the CMSIS tables are trimmed)
const uint32_t FFT_SIZE = 2048;
const uint32_t N_FREQS = FFT_SIZE / 2 + 1;
const uint32_t COS_BIN = 5;
const uint32_t SIN_BIN = 17;

const real_type DC_AMP = 0.25f;
const real_type COS_AMP = 0.5f;
const real_type SIN_AMP = 0.75f;
const real_type NQ_AMP = 0.125f;

/**
 * @brief Checks the spectrum layout that every FFT backend must follow.
 */
class FFTLayoutTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        // DC + cosine + sine + Nyquist, one known component per bin
        auto x = signal.get_write_ptr();
        for (uint32_t n = 0; n < FFT_SIZE; n++)
        {
            const double phase = 2.0 * M_PI * static_cast<double>(n) / FFT_SIZE;
            x[n] = static_cast<real_type>(DC_AMP + COS_AMP * std::cos(COS_BIN * phase) +
                                          SIN_AMP * std::sin(SIN_BIN * phase) + NQ_AMP * ((n % 2 == 0) ? 1.0 : -1.0));
        }

        // X[k] = sum_n x[n] e^{-2 pi i k n / N}
        expected.clear();
        auto X = expected.get_write_ptr();
        X[0] = DC_AMP * FFT_SIZE;
        X[2 * COS_BIN] = COS_AMP * FFT_SIZE / 2;
        X[2 * SIN_BIN + 1] = -SIN_AMP * FFT_SIZE / 2;
        X[2 * (N_FREQS - 1)] = NQ_AMP * FFT_SIZE;
    }

    const real_type spectrum_eps = 1e-2f;
    const real_type signal_eps = 1e-5f;

    FFT fft{ FFT_SIZE };
    AudioBuffer signal{ FFT_SIZE };
    AudioBuffer expected{ 2 * N_FREQS };
    AudioBuffer spectrum{ 2 * N_FREQS };
    AudioBuffer output{ 2 * N_FREQS };
};

TEST_F(FFTLayoutTest, ForwardLayout)
{
    fft.process(signal.get_read_ptr(), spectrum.get_write_ptr());
    expect_all_near(expected.get_read_ptr(), spectrum.get_read_ptr(), 2 * N_FREQS, spectrum_eps);
}

TEST_F(FFTLayoutTest, InverseLayout)
{
    fft.process_inverse(expected.get_read_ptr(), output.get_write_ptr());
    expect_all_near(signal.get_read_ptr(), output.get_read_ptr(), FFT_SIZE, signal_eps);
}

TEST_F(FFTLayoutTest, InPlaceRoundTrip)
{
    std::copy_n(signal.get_read_ptr(), FFT_SIZE, output.get_write_ptr());
    fft.process(output.get_read_ptr(), output.get_write_ptr());
    expect_all_near(expected.get_read_ptr(), output.get_read_ptr(), 2 * N_FREQS, spectrum_eps);
    fft.process_inverse(output.get_read_ptr(), output.get_write_ptr());
    expect_all_near(signal.get_read_ptr(), output.get_read_ptr(), FFT_SIZE, signal_eps);
}
