#include <exception>
#include <limits>
#include <new>

namespace audio_toolbox
{

_AUDIO_BUFFER_TEMPLATE
_AUDIO_BUFFER_TYPE::AudioBufferStatic()
{
    static_assert(static_cast<uint64_t>(LEN) * CHANNELS <=
                      (std::numeric_limits<size_t>::max() - MALLOC_V4SF_ALIGNMENT) / sizeof(T),
                  "AudioBufferStatic size in bytes does not fit in a size_t.");
    buffer = (T*)pffft_aligned_malloc(static_cast<size_t>(size()) * sizeof(T));
    if (buffer == nullptr)
    {
#if AT_NO_EXCEPTIONS == 1
        std::terminate();
#else
        throw std::bad_alloc();
#endif
    }
    clear();
}

_AUDIO_BUFFER_TEMPLATE
_AUDIO_BUFFER_TYPE::~AudioBufferStatic()
{
    pffft_aligned_free(buffer);
}

_AUDIO_BUFFER_TEMPLATE
T& _AUDIO_BUFFER_TYPE::operator[](uint64_t index) noexcept
{
    return buffer[index];
}

_AUDIO_BUFFER_TEMPLATE
T* _AUDIO_BUFFER_TYPE::begin() noexcept
{
    return buffer;
}

_AUDIO_BUFFER_TEMPLATE
const T* _AUDIO_BUFFER_TYPE::begin() const noexcept
{
    return buffer;
}

_AUDIO_BUFFER_TEMPLATE
T* _AUDIO_BUFFER_TYPE::end() noexcept
{
    return buffer + size();
}

_AUDIO_BUFFER_TEMPLATE
const T* _AUDIO_BUFFER_TYPE::end() const noexcept
{
    return buffer + size();
}

_AUDIO_BUFFER_TEMPLATE
const T* _AUDIO_BUFFER_TYPE::get_read_ptr() const noexcept
{
    return buffer;
}

_AUDIO_BUFFER_TEMPLATE
T* _AUDIO_BUFFER_TYPE::get_write_ptr() const noexcept
{
    return buffer;
}

_AUDIO_BUFFER_TEMPLATE
uint32_t _AUDIO_BUFFER_TYPE::get_len() const noexcept
{
    return LEN;
}

_AUDIO_BUFFER_TEMPLATE
uint32_t _AUDIO_BUFFER_TYPE::get_channels() const noexcept
{
    return CHANNELS;
}

_AUDIO_BUFFER_TEMPLATE
uint64_t _AUDIO_BUFFER_TYPE::size() const noexcept
{
    return static_cast<uint64_t>(LEN) * CHANNELS;
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::copy_to(T* output) noexcept
{
    std::copy(buffer, buffer + size(), output);
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::copy_channel_to(uint32_t channel, AudioBufferStatic<LEN, 1, T>& dst) noexcept
{
    for (uint64_t i = 0; i < LEN; i++)
    {
        dst[i] = buffer[i * CHANNELS + channel];
    }
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::copy_channel_from(uint32_t channel, AudioBufferStatic<LEN, 1, T>& src) noexcept
{
    for (uint64_t i = 0; i < LEN; i++)
    {
        buffer[i * CHANNELS + channel] = src[i];
    }
}

_AUDIO_BUFFER_TEMPLATE
template <typename... Buffers>
void _AUDIO_BUFFER_TYPE::interleave_from(Buffers&... buffers) noexcept
{
    static_assert(sizeof...(Buffers) == CHANNELS, "Number of buffers must match number of channels");
    std::array<AudioBufferStatic<LEN, 1, T>*, CHANNELS> buffer_array = { &buffers... };
    for (uint64_t i = 0; i < LEN; i++)
    {
        for (uint32_t j = 0; j < CHANNELS; j++)
        {
            buffer[i * CHANNELS + j] = (*buffer_array[j])[i];
        }
    }
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::clear() noexcept
{
    std::fill(buffer, buffer + size(), T(0));
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::scale(T gain) noexcept
{
    apply_gain(buffer, size(), gain);
}

_AUDIO_BUFFER_TEMPLATE
void _AUDIO_BUFFER_TYPE::scale_db(T gain_db) noexcept
{
    apply_gain_db(buffer, size(), gain_db);
}

// Real <-> Complex conversions // == == == == == == == == == == == == == ==

void audio_buffer_to_complex(const real_type* interleaved_buffer,
                             std::complex<real_type>* complex_buffer,
                             uint32_t len,
                             uint32_t n_CHANNELS) noexcept
{
    auto* buff_0 = interleaved_buffer;
    auto* buff_1 = complex_buffer;
    for (uint32_t i = 0; i < len; i++)
    {
        for (uint32_t j = 0; j < n_CHANNELS; j++)
        {
            auto real = buff_0[2 * i * n_CHANNELS + j];
            auto imag = buff_0[(2 * i + 1) * n_CHANNELS + j];
            buff_1[i * n_CHANNELS + j] = std::complex<real_type>{ real, imag };
        }
    }
}

template <uint32_t CHANNELS, uint32_t LEN>
void audio_buffer_to_complex(AudioBufferStatic<2 * LEN, CHANNELS, real_type>& interleaved_buffer,
                             AudioBufferStatic<LEN, CHANNELS, std::complex<real_type>>& complex_buffer) noexcept
{
    audio_buffer_to_complex(interleaved_buffer.get_read_ptr(),
                            complex_buffer.get_write_ptr(),
                            complex_buffer.get_len(),
                            CHANNELS);
}

void audio_buffer_from_complex(real_type* interleaved_buffer,
                               const std::complex<real_type>* complex_buffer,
                               uint32_t len,
                               uint32_t n_CHANNELS) noexcept
{
    auto* buff_0 = complex_buffer;
    auto* buff_1 = interleaved_buffer;
    for (uint32_t i = 0; i < len; i++)
    {
        for (uint32_t j = 0; j < n_CHANNELS; j++)
        {
            auto x = buff_0[i * n_CHANNELS + j];
            buff_1[(2 * i) * n_CHANNELS + j] = x.real();
            buff_1[(2 * i + 1) * n_CHANNELS + j] = x.imag();
        }
    }
}

template <uint32_t CHANNELS, uint32_t LEN>
void audio_buffer_from_complex(AudioBufferStatic<2 * LEN, CHANNELS, real_type>& interleaved_buffer,
                               AudioBufferStatic<LEN, CHANNELS, std::complex<real_type>>& complex_buffer) noexcept
{
    audio_buffer_from_complex(interleaved_buffer.get_write_ptr(),
                              complex_buffer.get_read_ptr(),
                              complex_buffer.get_len(),
                              CHANNELS);
}

} // namespace audio_toolbox
