#pragma once

/*
 * Credits to
 * https://signalsmith-audio.co.uk/writing/2021/lets-write-a-reverb/
 * https://github.com/Signalsmith-Audio/reverb-example-code
 */

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "audio_toolbox/core/types.hpp"
#include "audio_toolbox/processors/base_processor.hpp"
#include "audio_toolbox/processors/delay/fractional_delay.hpp"
#include "audio_toolbox/static/macros.hpp"

namespace audio_toolbox
{

/**
 * @brief Multichannel delay stage of a diffusion block: each channel goes
 * through its own randomized fractional delay line.
 */
class DiffusionStep : public BaseProcessor<DiffusionStep>
{
    std::vector<std::unique_ptr<FractionalDelay>> delay_lines;

  public:
    AT_DISABLE_COPY_AND_MOVE_M(DiffusionStep);

    /**
     * @param delay_lines Fractional delay lines, moved into the step. The
     * number of delay lines determines the number of input and output channels.
     * Each delay line can only delay up to the delay it was constructed with.
     * @param min_delay Minimum delay in samples for randomization.
     * @param max_delay Maximum delay in samples for randomization.
     */
    DiffusionStep(std::span<std::unique_ptr<FractionalDelay>> delay_lines,
                  real_type min_delay = 0.0f,
                  real_type max_delay = 300.0f)
        : BaseProcessor(static_cast<uint32_t>(delay_lines.size()), static_cast<uint32_t>(delay_lines.size()))
    {
        for (auto& dl : delay_lines)
        {
            this->delay_lines.push_back(std::move(dl));
            this->delay_lines.back()->set_random_range(min_delay, max_delay);
            this->delay_lines.back()->randomize();
        }
    }

    inline void reset() noexcept
    {
        for (auto& dl : delay_lines)
        {
            dl->reset();
        }
    }

    inline void process_sample(const real_type* input, real_type* output) noexcept
    {
        for (size_t i = 0; i < delay_lines.size(); i++)
        {
            output[i] = delay_lines[i]->process_mono_sample(input[i]);
        }
    }
};

} // namespace audio_toolbox
