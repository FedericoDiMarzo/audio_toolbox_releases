#if AT_FFT_IMPLEMENTATION == 0

    #include "audio_toolbox/processors/spectral/fft.hpp"


using namespace audio_toolbox;

FFT::FFT(uint32_t fft_size)
    : fft_size(fft_size)
{
    if (fft_size < MIN_FFT_SIZE || !is_power_of_two(fft_size))
    {
        AT_THROW_M(std::invalid_argument, "FFT size must be a power of two, at least 32.");
    }
    pffft_setup = pffft_new_setup(fft_size, PFFFT_REAL);
}

FFT::~FFT()
{
    pffft_destroy_setup(pffft_setup);
}

uint32_t FFT::get_work_size() const noexcept
{
    // pffft work area, then a copy of the input of the inverse
    return 2 * get_work_stride();
}

void FFT::process(const real_type* input, real_type* output) noexcept
{
    process(input, output, work_buffer.get_write_ptr());
}

void FFT::process_inverse(const real_type* input, real_type* output) noexcept
{
    process_inverse(input, output, work_buffer.get_write_ptr());
}

void FFT::process(const real_type* input, real_type* output, real_type* work) const noexcept
{
    pffft_transform_ordered(pffft_setup, input, output, work, PFFFT_FORWARD);
    // We need to move the Nyquist frequency at the correct place
    output[fft_size] = output[1]; // nq.real
    output[fft_size + 1] = 0.0f;  // nq.imag
    output[1] = 0.0f;             // dc.imag
}

void FFT::process_inverse(const real_type* input, real_type* output, real_type* work) const noexcept
{
    real_type* process_buffer_p = work + get_work_stride();

    // Copying the input buffer and moving
    // back the Nyquist frequency
    std::copy(input, input + (2 * get_n_freqs() - 1), process_buffer_p);
    process_buffer_p[1] = process_buffer_p[fft_size]; // nq.real

    // Applying the inverse FFT
    pffft_transform_ordered(pffft_setup, process_buffer_p, output, work, PFFFT_BACKWARD);

    // Scaling the output
    apply_gain(output, fft_size, 1.0f / static_cast<real_type>(fft_size));
}
#endif // AT_FFT_IMPLEMENTATION == 0