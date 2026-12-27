// SPDX-FileCopyrightText: Copyright 2022 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cmath>
#include <span>
#include <vector>

#include "audio_core/adsp/apps/audio_renderer/command_list_processor.h"
#include "audio_core/renderer/command/effect/compressor.h"
#include "audio_core/renderer/effect/compressor.h"

namespace AudioCore::Renderer {

constexpr f32 KneeWidth = 3.0f;
// Mix buffers hold samples at 16-bit scale.
constexpr f32 SampleScale = 32768.0f;
constexpr f32 SilenceLevel = -100.0f;

static f32 DecibelToLinear(f32 decibels) {
    return std::pow(10.0f, decibels / 20.0f);
}

static void SetCompressorEffectParameter(const CompressorInfo::ParameterVersion2& params,
                                         CompressorInfo::State& state) {
    const f32 ratio{1.0f / params.compressor_ratio};
    const f32 makeup_gain{
        params.makeup_gain_enabled ? params.threshold * 0.5f * (ratio - 1.0f) - 3.0f : 0.0f};
    state.makeup_gain = makeup_gain;
    state.unk_18 = params.unk_28; // gain_coefficient = attack_coefficient
    state.unk_0C = (1.0f - ratio) / (2.0f * KneeWidth);
    state.unk_10 = params.threshold - KneeWidth / 2.0f;
    state.unk_14 = params.threshold + KneeWidth / 2.0f;
    state.unk_20 = DecibelToLinear(params.out_gain + makeup_gain);
}

static void InitializeCompressorEffect(const CompressorInfo::ParameterVersion2& params,
                                       CompressorInfo::State& state) {
    state = {};
    state.unk_00 = 0.0f; // input_mean_square
    state.unk_04 = 1.0f; // gain_target
    state.unk_08 = 1.0f; // gain
    SetCompressorEffectParameter(params, state);
}

static f32 CompressorGainTarget(const CompressorInfo::ParameterVersion2& params,
                                const CompressorInfo::State& state, f32 mean_square) {
    const f32 level{mean_square < 1.0e-10f ? SilenceLevel : std::log10(mean_square) * 10.0f};
    if (level < state.unk_10) {
        return 1.0f;
    }
    if (level >= state.unk_14) {
        return DecibelToLinear((1.0f / params.compressor_ratio - 1.0f) * (level - params.threshold));
    }
    return DecibelToLinear((level - state.unk_10) * (level - state.unk_10) * -state.unk_0C);
}

static void ApplyCompressorEffect(const CompressorInfo::ParameterVersion2& params,
                                  CompressorInfo::State& state, bool enabled,
                                  std::span<std::span<const s32>> input_buffers,
                                  std::span<std::span<s32>> output_buffers, u32 sample_count) {
    if (!enabled) {
        for (s16 channel = 0; channel < params.channel_count; channel++) {
            if (params.inputs[channel] != params.outputs[channel]) {
                std::memcpy(output_buffers[channel].data(), input_buffers[channel].data(),
                            output_buffers[channel].size_bytes());
            }
        }
        return;
    }

    f32 input_mean_square{state.unk_00};
    f32 gain_target{state.unk_04};
    f32 gain{state.unk_08};
    f32 gain_coefficient{state.unk_18};

    for (u32 i = 0; i < sample_count; i++) {
        f32 mean_square{0.0f};
        for (s16 channel = 0; channel < params.channel_count; channel++) {
            const f32 sample{static_cast<f32>(input_buffers[channel][i]) / SampleScale};
            mean_square += sample * sample;
        }
        input_mean_square += params.unk_24 * (mean_square / params.channel_count - input_mean_square);

        const f32 target{CompressorGainTarget(params, state, input_mean_square)};
        f32 next_gain_target{target};
        f32 coefficient{params.unk_28};
        if (gain_target - target <= 0.08f) {
            coefficient = params.unk_2C;
            if (gain_target - target >= -0.08f) {
                if (std::abs(gain - target) >= 0.001f) {
                    next_gain_target = gain_target;
                }
                coefficient = gain_coefficient;
            }
        }
        gain += coefficient * (target - gain);

        for (s16 channel = 0; channel < params.channel_count; channel++) {
            output_buffers[channel][i] =
                static_cast<s32>(static_cast<f32>(input_buffers[channel][i]) * gain * state.unk_20);
        }
        gain_target = next_gain_target;
        gain_coefficient = coefficient;
    }

    state.unk_00 = input_mean_square;
    state.unk_04 = gain_target;
    state.unk_08 = gain;
    state.unk_18 = gain_coefficient;
}

void CompressorCommand::Dump([[maybe_unused]] const AudioRenderer::CommandListProcessor& processor,
                             std::string& string) {
    string += fmt::format("CompressorCommand\n\tenabled {} \n\tinputs: ", effect_enabled);
    for (s16 i = 0; i < parameter.channel_count; i++) {
        string += fmt::format("{:02X}, ", inputs[i]);
    }
    string += "\n\toutputs: ";
    for (s16 i = 0; i < parameter.channel_count; i++) {
        string += fmt::format("{:02X}, ", outputs[i]);
    }
    string += "\n";
}

void CompressorCommand::Process(const AudioRenderer::CommandListProcessor& processor) {
    std::array<std::span<const s32>, MaxChannels> input_buffers{};
    std::array<std::span<s32>, MaxChannels> output_buffers{};

    for (s16 i = 0; i < parameter.channel_count; i++) {
        input_buffers[i] = processor.mix_buffers.subspan(inputs[i] * processor.sample_count,
                                                         processor.sample_count);
        output_buffers[i] = processor.mix_buffers.subspan(outputs[i] * processor.sample_count,
                                                          processor.sample_count);
    }

    auto state_{reinterpret_cast<CompressorInfo::State*>(state)};

    if (effect_enabled) {
        if (parameter.state == CompressorInfo::ParameterState::Updating) {
            SetCompressorEffectParameter(parameter, *state_);
        } else if (parameter.state == CompressorInfo::ParameterState::Initialized) {
            InitializeCompressorEffect(parameter, *state_);
        }
    }

    ApplyCompressorEffect(parameter, *state_, effect_enabled, input_buffers, output_buffers,
                          processor.sample_count);
}

bool CompressorCommand::Verify(const AudioRenderer::CommandListProcessor& processor) {
    return true;
}

} // namespace AudioCore::Renderer
