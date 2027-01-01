#include "audio_toolbox/processors/delay/fractional_delay.hpp"

#include <algorithm>

using namespace audio_toolbox;

FractionalDelay::FractionalDelay(real_type delay, std::unique_ptr<WavetableOscillator> lfo)
    : delay_line(static_cast<uint32_t>(delay) + 1),
      lfo(std::move(lfo)),
      delay(delay),
      delay_rand_min(0.0f),
      delay_rand_max(delay),
      modulation_depth(0.0f)
{
    set_delay(delay);
    set_random_range(0.0f, delay);
    reset();
}

void FractionalDelay::set_modulation_frequency(real_type freq, real_type freq_max) noexcept
{
    if (!lfo)
    {
        return;
    }

    freq = clip(freq, 0.0f, lfo->get_sample_rate() / 2.0f);

    if (freq_max > freq)
    {
        freq = get_random_real(freq, freq_max);
    }

    lfo->set_frequency(freq);
}

real_type FractionalDelay::get_modulation_frequency() const noexcept
{
    if (!lfo)
    {
        return 0.0f;
    }
    return lfo->get_frequency();
}

real_type FractionalDelay::process_mono_sample(

    real_type input) noexcept
{
    real_type delay_delta;
    if (lfo)
    {
        delay_delta = modulation_depth * lfo->generate_sample();
    }
    else
    {
        delay_delta = 0.0f;
    }
    auto& cb = delay_line.get_buffer();
    cb.push(input);
    // Clamp the modulated delay so the two taps stay inside the buffer. At the
    // maximum delay the integer part is lowered by one and the fraction is 1.
    const uint32_t max_delay = delay_line.get_max_delay();
    real_type current_delay = clip(delay + delay_delta, 0.0f, static_cast<real_type>(max_delay));
    uint32_t delay_int = std::min(static_cast<uint32_t>(current_delay), max_delay - 1);
    real_type delay_dec = current_delay - delay_int;
    real_type val1 = cb[delay_int];
    real_type val2 = cb[delay_int + 1];
    return linear_interpolation(val1, val2, delay_dec);
}
