#if AT_FFT_IMPLEMENTATION == 1


    #include "audio_toolbox/processors/spectral/fft.hpp"

using namespace audio_toolbox;

FFT::FFT(uint32_t fft_size)
    : fft_size(fft_size)
{
    if (fft_size < MIN_FFT_SIZE || !is_power_of_two(fft_size))
    {
        AT_THROW_M(std::invalid_argument, "FFT size must be a power of two, at least 32.");
    }

    // The vendored CMSIS tables only cover some sizes (2048 and 4096)
    if (fft_size > UINT16_MAX || arm_rfft_fast_init_f32(&arm_rfft_instance, fft_size) != ARM_MATH_SUCCESS)
    {
        AT_THROW_M(std::invalid_argument, "FFT size not supported by the CMSIS FFT.");
    }
}

FFT::~FFT() {}

uint32_t FFT::get_work_size() const noexcept
{
    return get_work_stride();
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
    // Copying on the scratch to avoid changing the input buffer
    std::copy_n(input, fft_size, work);

    // Computing the FFT (the instance is only read)
    arm_rfft_fast_f32(const_cast<arm_rfft_fast_instance_f32*>(&arm_rfft_instance), work, output, 0);

    // CMSIS packs the Nyquist real part in output[1]: move it to its own bin
    output[fft_size] = output[1]; // nq.real
    output[fft_size + 1] = 0.0f;  // nq.imag
    output[1] = 0.0f;             // dc.imag
}

void FFT::process_inverse(const real_type* input, real_type* output, real_type* work) const noexcept
{
    // Copying on the scratch to avoid changing the input buffer, and packing
    // the Nyquist real part in work[1] as CMSIS expects
    std::copy_n(input, fft_size, work);
    work[1] = input[fft_size]; // nq.real

    // Computing the IFFT, already scaled by 1 / fft_size (the instance is only read)
    arm_rfft_fast_f32(const_cast<arm_rfft_fast_instance_f32*>(&arm_rfft_instance), work, output, 1);
}

#endif // AT_FFT_IMPLEMENTATION == 1