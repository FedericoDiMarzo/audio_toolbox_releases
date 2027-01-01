#include "audio_toolbox/processors/oscillators/wavetable_oscillator.hpp"

#include <cmath>

using namespace audio_toolbox;

WavetableOscillator::WavetableOscillator(LookupTable lut,
                                         uint32_t sample_rate,
                                         real_type frequency,
                                         real_type normalized_phase)
    : BaseOscillator(sample_rate, frequency, normalized_phase),
      lut(lut)
{
    set_frequency(frequency);
    reset();
}

void WavetableOscillator::reset() noexcept
{
    BaseOscillator::reset();
    table_idx = normalized_phase * lut.get_arg_range() + lut.get_arg_min();
}

void WavetableOscillator::set_frequency(real_type frequency) noexcept
{
    BaseOscillator::set_frequency(frequency);
    // Wrap the per-sample phase increment into [0, 1) so that negative
    // frequencies and frequencies above the sample rate keep the table index
    // in range with a single wrap per sample.
    real_type phase_increment = std::fmod(frequency / static_cast<real_type>(sample_rate), 1.0f);
    if (phase_increment < 0.0f)
    {
        phase_increment += 1.0f;
    }
    if (!(phase_increment < 1.0f)) // rounding after the negative wrap, or NaN
    {
        phase_increment = 0.0f;
    }
    table_idx_increment = phase_increment * lut.get_arg_range();
}

real_type WavetableOscillator::generate_sample() noexcept

{
    real_type y = lut(table_idx);
    table_idx += table_idx_increment;
    if (table_idx >= lut.get_arg_max())
    {
        table_idx -= lut.get_arg_range();
    }
    return y;
}

void WavetableOscillator::randomize() noexcept
{
    set_initial_phase(get_random_real(0.0f, 1.0f));
    reset();
}
