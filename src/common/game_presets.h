// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/settings.h"

namespace Settings {

inline constexpr u64 MarioKartWorldProgramId = 0x0400C3F00006E000ULL;
inline constexpr u64 OcarinaOfTimeProgramId = 0x0400486024DEC000ULL;

inline void SetMarioKartWorldRecommendedSettings(Values& settings, bool global) {
    const auto session = [global](auto& setting, auto value) {
        setting.SetGlobal(global);
        setting.SetValue(value);
    };
    session(settings.renderer_backend, RendererBackend::Vulkan);
    session(settings.resolution_setup, ResolutionSetup::Res1X);
    session(settings.gpu_accuracy, GpuAccuracy::Low);
    session(settings.use_asynchronous_shaders, true);
    session(settings.astc_recompression, AstcRecompression::Bc3);
    session(settings.vram_usage_mode, VramUsageMode::Conservative);
    session(settings.use_reactive_flushing, false);
    session(settings.vsync_mode, VSyncMode::FifoRelaxed);
    session(settings.use_docked_mode, ConsoleMode::Handheld);
    session(settings.scaling_filter, ScalingFilter::Fsr);
    session(settings.anti_aliasing, AntiAliasing::Smaa);
}

inline bool ApplyMarioKartWorldPreset(Values& settings, u64 program_id, bool accepted) {
    if (!accepted || program_id != MarioKartWorldProgramId) {
        return false;
    }
    SetMarioKartWorldRecommendedSettings(settings, false);
    return true;
}

/// Automatically promotes global entry-tier defaults (GPU Low + Reactive Flushing Off) to
/// balanced compatibility defaults (GPU Normal + Reactive Flushing On) for the current session
/// when launching any title other than Ocarina of Time or Mario Kart World, unless the user
/// already set an explicit per-game override.
inline bool ApplyNonOotCompatibilityPreset(Values& settings, u64 program_id) {
    if (program_id == 0 || program_id == OcarinaOfTimeProgramId ||
        program_id == MarioKartWorldProgramId) {
        return false;
    }
    bool changed = false;
    if (settings.gpu_accuracy.UsingGlobal() &&
        settings.gpu_accuracy.GetValue() == GpuAccuracy::Low) {
        settings.gpu_accuracy.SetGlobal(false);
        settings.gpu_accuracy.SetValue(GpuAccuracy::Normal);
        changed = true;
    }
    if (settings.use_reactive_flushing.UsingGlobal() &&
        !settings.use_reactive_flushing.GetValue()) {
        settings.use_reactive_flushing.SetGlobal(false);
        settings.use_reactive_flushing.SetValue(true);
        changed = true;
    }
    return changed;
}

} // namespace Settings
