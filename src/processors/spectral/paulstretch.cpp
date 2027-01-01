#include "audio_toolbox/processors/spectral/paulstretch.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "audio_toolbox/math/math.hpp"
#include "audio_toolbox/static/constexpr.hpp"

using namespace audio_toolbox;

// Resources // == == == == == == == == == == == == == == == == == == == == == ==

PaulStretchResources::PaulStretchResources(const std::vector<uint32_t>& fft_sizes)
{
    if (fft_sizes.empty())
    {
        AT_THROW_M(std::invalid_argument, "At least one FFT size must be provided.");
    }

    ffts.reserve(fft_sizes.size());
    windows.reserve(fft_sizes.size());
    for (uint32_t n : fft_sizes)
    {
        if (n < FFT::MIN_FFT_SIZE || !is_power_of_two(n))
        {
            AT_THROW_M(std::invalid_argument, "FFT sizes must be powers of two, at least 32.");
        }
        ffts.push_back(std::make_unique<FFT>(n));
        windows.push_back(std::make_unique<AudioBuffer>(n));
        windows.back()->copy_from(hann_window(n, true).data());
        max_fft_size = std::max(max_fft_size, n);
        max_work_size = std::max(max_work_size, ffts.back()->get_work_size());
    }
}

// Construction // == == == == == == == == == == == == == == == == == == == == ==

PaulStretch::PaulStretch(const PaulStretchResources& resources, uint32_t seed)
    : resources(resources),
      rng(seed),
      history(resources.get_max_fft_size()),
      tail(resources.get_max_fft_size() / 2),
      out_hop(resources.get_max_fft_size() / 2),
      frame(resources.get_max_fft_size()),
      spectrum(resources.get_max_fft_size() + 2),
      hook_scratch(resources.get_max_fft_size() + 2),
      work(resources.get_max_work_size())
{
    reset();
}

// Setters // == == == == == == == == == == == == == == == == == == == == == ==

void PaulStretch::set_source(const real_type* data, uint32_t length) noexcept
{
    source = data;
    source_len = data != nullptr ? length : 0;
}

void PaulStretch::set_position(double new_position, double new_rate) noexcept
{
    position = new_position;
    rate = new_rate;
    elapsed = 0.0;
}

double PaulStretch::get_position() const noexcept
{
    return position + rate * elapsed;
}

void PaulStretch::set_loop(double start, double end) noexcept
{
    loop_start = std::max(0.0, start);
    loop_end = std::max(loop_start + 1.0, end);
    loop_on = true;
}

void PaulStretch::clear_loop() noexcept
{
    loop_on = false;
}

void PaulStretch::set_fft_index(uint32_t index) noexcept
{
    pending_fft_index = std::min(index, resources.get_num_sizes() - 1);
}

void PaulStretch::set_phase_randomization_amount(real_type amt) noexcept
{
    phase_rand_amt = std::clamp(amt, 0.0f, 1.0f);
}

void PaulStretch::set_seed(uint32_t seed) noexcept
{
    rng.set_seed(seed);
}

void PaulStretch::set_spectral_hook(SpectralHook new_hook, void* user) noexcept
{
    hook = new_hook;
    hook_user = user;
}

// Processing // == == == == == == == == == == == == == == == == == == == == ==

void PaulStretch::restart(uint32_t start_offset) noexcept
{
    needs_restart = true;
    restart_offset = start_offset;
}

void PaulStretch::reset() noexcept
{
    history.clear();
    tail.clear();
    out_hop.clear();
    frame.clear();
    spectrum.clear();
    hook_scratch.clear();
    work.clear();
    hop_pos = 0;
    restart(0);
}

void PaulStretch::process(real_type* output, uint32_t n) noexcept
{
    uint32_t done = 0;
    while (done < n)
    {
        if (needs_restart)
        {
            start_frames();
        }
        else if (hop_pos >= get_hopsize())
        {
            next_hop();
        }

        const uint32_t m = std::min(n - done, get_hopsize() - hop_pos);
        const real_type* y = out_hop.get_read_ptr() + hop_pos;
        std::copy(y, y + m, output + done);
        hop_pos += m;
        done += m;
        elapsed += m;
    }
}

void PaulStretch::start_frames() noexcept
{
    fft_index = pending_fft_index;
    const uint32_t hop = get_hopsize();
    const uint32_t offset = std::min(restart_offset, hop - 1);
    needs_restart = false;
    restart_offset = 0;

    // The hop started offset samples before the current position
    const double x = get_position() - rate * offset;

    // Pre-roll frame on [x - 2 hop, x): only its second half is kept, as the
    // overlap of the first output hop, which so comes at full level
    real_type* h = history.get_write_ptr();
    for (uint32_t i = 0; i < 2 * hop; i++)
    {
        h[i] = sample_at(x - 2.0 * hop + i);
    }
    synthesize_frame();
    std::copy(frame.get_read_ptr() + hop, frame.get_read_ptr() + 2 * hop, tail.get_write_ptr());

    // First frame on [x - hop, x + hop), centred on the position
    slide_and_synthesize(x);
    hop_pos = offset;
}

void PaulStretch::next_hop() noexcept
{
    if (pending_fft_index != fft_index)
    {
        // Another size: the history and the overlap don't fit any more
        start_frames();
        return;
    }
    slide_and_synthesize(get_position());
    hop_pos = 0;
}

void PaulStretch::slide_and_synthesize(double x) noexcept
{
    const uint32_t hop = get_hopsize();
    real_type* h = history.get_write_ptr();

    // Slide by one hop and append the hop read at the position: the window
    // is then centred on it
    std::memmove(h, h + hop, hop * sizeof(real_type));
    for (uint32_t i = 0; i < hop; i++)
    {
        h[hop + i] = sample_at(x + i);
    }
    synthesize_frame();

    // Overlap and add
    const real_type* f = frame.get_read_ptr();
    real_type* t = tail.get_write_ptr();
    real_type* y = out_hop.get_write_ptr();
    for (uint32_t i = 0; i < hop; i++)
    {
        y[i] = t[i] + f[i];
    }
    std::copy(f + hop, f + 2 * hop, t);
}

void PaulStretch::synthesize_frame() noexcept
{
    const uint32_t n = get_fft_size();
    const uint32_t n_freqs = n / 2 + 1;
    const FFT& fft = resources.get_fft(fft_index);
    const real_type* win = resources.get_window(fft_index);
    const real_type* h = history.get_read_ptr();
    real_type* f = frame.get_write_ptr();
    real_type* spec = spectrum.get_write_ptr();

    for (uint32_t i = 0; i < n; i++)
    {
        f[i] = h[i] * win[i];
    }
    fft.process(f, spec, work.get_write_ptr());
    if (hook != nullptr)
    {
        hook(hook_user, spec, hook_scratch.get_write_ptr(), n_freqs, n);
    }
    randomize_phase(spec, n_freqs, phase_rand_amt, rng);
    fft.process_inverse(spec, f, work.get_write_ptr());
    for (uint32_t i = 0; i < n; i++)
    {
        f[i] *= win[i];
    }
}

double PaulStretch::wrap(double x) const noexcept
{
    if (!loop_on)
    {
        return x;
    }
    const double span = loop_end - loop_start;
    const double r = std::fmod(x - loop_start, span);
    return loop_start + (r < 0.0 ? r + span : r);
}

real_type PaulStretch::sample_at(double x) const noexcept
{
    x = wrap(x);
    // Also rejects NaN, and keeps the cast below in range
    if (!(x > -1.0 && x < static_cast<double>(source_len)))
    {
        return 0.0f;
    }
    const double i0 = std::floor(x);
    const auto frac = static_cast<real_type>(x - i0);
    const real_type s0 = sample(static_cast<long long>(i0));
    const double x1 = wrap(i0 + 1.0);
    const real_type s1 = x1 < static_cast<double>(source_len) ? sample(static_cast<long long>(std::floor(x1))) : 0.0f;
    return s0 + frac * (s1 - s0);
}
