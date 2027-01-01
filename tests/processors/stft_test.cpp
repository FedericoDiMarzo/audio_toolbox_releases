#include "audio_toolbox/processors/spectral/stft.hpp"
#include "test_utilities.hpp"

const uint32_t FFT_SIZE = 32;
const uint32_t N_FREQS = FFT_SIZE / 2 + 1;
const uint32_t N_FRAMES = 10;
const uint32_t WIN_SIZE = FFT_SIZE / 2;
const uint32_t HOPSIZE = WIN_SIZE / 2;

using namespace audio_toolbox;

class STFTTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        set_random_seed(0);
        set_random_input();
    }

    void TearDown() override {}

    void set_random_input()
    {
        white_noise.process(input.get_write_ptr(), input.get_num_samples(), 1);
        white_noise.process(input_stft.get_write_ptr(), input_stft.get_num_samples(), 1);
    }

    float eps = 1e-5f;

    AudioBuffer input{ FFT_SIZE };
    AudioBuffer output{ 2 * N_FREQS };
    AudioBuffer tmp_buff{ 2 * N_FREQS };
    AudioBuffer input_stft{ N_FRAMES * HOPSIZE };
    AudioBuffer output_stft{ N_FRAMES * HOPSIZE };
    WhiteNoiseGen white_noise;
    STFT stft{ WIN_SIZE, FFT_SIZE };
    FFT& fft = stft.get_fft();
};

TEST_F(STFTTest, ComputeFFTReordering)
{
    fft.process(input.get_read_ptr(), output.get_write_ptr());
    // DC
    EXPECT_NEAR(output[1], 0.0f, eps);
    // Nyquist
    EXPECT_NEAR(output[FFT_SIZE + 1], 0.0f, eps);
}

TEST_F(STFTTest, TestFFTInversion)
{
    auto x = input.get_read_ptr();
    auto y = output.get_write_ptr();
    auto tmp = tmp_buff.get_write_ptr();
    fft.process(x, tmp);
    fft.process_inverse(tmp, y);
    expect_all_near(x, y, FFT_SIZE, eps);
}

TEST_F(STFTTest, TestSTFTInversion)
{
    auto x = input_stft.get_read_ptr();
    auto y = output_stft.get_read_ptr();
    auto x_p = input_stft.get_read_ptr();
    auto y_p = output_stft.get_write_ptr();
    auto tmp = tmp_buff.get_write_ptr();

    for (unsigned int i = 0; i < N_FRAMES - 1; i++)
    {
        stft.process(x_p, tmp);
        stft.process_inverse(tmp, y_p);
        x_p += HOPSIZE;
        y_p += HOPSIZE;
    }
    expect_all_near(x, y + HOPSIZE, input_stft.get_num_samples() - 4 * HOPSIZE, eps);
}

TEST_F(STFTTest, TestFFTWithExternalScratch)
{
    AudioBuffer work{ fft.get_work_size() };
    AudioBuffer spec_ref{ 2 * N_FREQS };
    AudioBuffer roundtrip{ FFT_SIZE };
    const FFT& shared = fft;

    fft.process(input.get_read_ptr(), spec_ref.get_write_ptr());
    shared.process(input.get_read_ptr(), output.get_write_ptr(), work.get_write_ptr());
    expect_all_near(spec_ref.get_read_ptr(), output.get_read_ptr(), 2 * N_FREQS, 0.0f);

    shared.process_inverse(output.get_read_ptr(), roundtrip.get_write_ptr(), work.get_write_ptr());
    expect_all_near(input.get_read_ptr(), roundtrip.get_read_ptr(), FFT_SIZE, eps);
}

TEST_F(STFTTest, TestSTFTZeroPadding)
{
    // With WIN_SIZE < FFT_SIZE, each frame must be the FFT of the windowed
    // frame zero-padded to FFT_SIZE, independent of the previous frames.
    static_assert(WIN_SIZE < FFT_SIZE);
    AudioBuffer padded{ FFT_SIZE };
    AudioBuffer frame{ WIN_SIZE };
    AudioBuffer expected{ 2 * N_FREQS };
    const real_type* window = stft.get_window_write_ptr();
    const real_type* x_p = input_stft.get_read_ptr();
    FFT reference_fft{ FFT_SIZE };

    for (unsigned int i = 0; i < N_FRAMES; i++)
    {
        // Sliding analysis frame: previous hop followed by the new one
        std::copy(frame.get_read_ptr() + HOPSIZE, frame.get_read_ptr() + WIN_SIZE, frame.get_write_ptr());
        std::copy(x_p, x_p + HOPSIZE, frame.get_write_ptr() + HOPSIZE);

        padded.clear();
        for (unsigned int n = 0; n < WIN_SIZE; n++)
        {
            padded[n] = frame[n] * window[n];
        }
        reference_fft.process(padded.get_read_ptr(), expected.get_write_ptr());

        stft.process(x_p, output.get_write_ptr());
        expect_all_near(expected.get_read_ptr(), output.get_read_ptr(), 2 * N_FREQS, eps);
        x_p += HOPSIZE;
    }
}

TEST(FFTSizeTest, RejectsUnsupportedSizes)
{
    EXPECT_THROW(FFT(0), std::invalid_argument);
    EXPECT_THROW(FFT(4), std::invalid_argument);
    EXPECT_THROW(FFT(16), std::invalid_argument);
    EXPECT_THROW(FFT(48), std::invalid_argument);
    EXPECT_NO_THROW(FFT(32));
    EXPECT_THROW(STFT(16, 16), std::invalid_argument);
}
