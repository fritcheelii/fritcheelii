// SPDX-FileCopyrightText: Copyright 2026 FritCheeLii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdlib>

#include "common/common_types.h"

namespace Common::TasStage {

inline std::atomic<u32> g_last_frame_draws{0};
inline std::atomic<u32> g_current_stage{0};
inline std::atomic<u32> g_high_draw_streak{0};
inline std::atomic<u32> g_total_frames{0};

inline void Reset() {
    g_last_frame_draws.store(0, std::memory_order_relaxed);
    g_current_stage.store(0, std::memory_order_relaxed);
    g_high_draw_streak.store(0, std::memory_order_relaxed);
    g_total_frames.store(0, std::memory_order_relaxed);
}

inline u32 GetStage1DrawThreshold() {
    static const u32 threshold = [] {
        const char* env = std::getenv("FRITCHEELII_TAS_STAGE1_DRAWS");
        if (env != nullptr && env[0] != '\0') {
            const long val = std::strtol(env, nullptr, 10);
            if (val > 0 && val < 100000) {
                return static_cast<u32>(val);
            }
        }
        return u32{250};
    }();
    return threshold;
}

inline bool NoteFrameDraws(u32 draws) {
    g_last_frame_draws.store(draws, std::memory_order_relaxed);
    const u32 frames = g_total_frames.fetch_add(1, std::memory_order_relaxed) + 1;
    if (g_current_stage.load(std::memory_order_relaxed) == 0 && frames >= 60) {
        if (draws >= GetStage1DrawThreshold()) {
            const u32 streak = g_high_draw_streak.fetch_add(1, std::memory_order_relaxed) + 1;
            if (streak >= 15) {
                g_current_stage.store(1, std::memory_order_release);
                return true;
            }
        } else {
            g_high_draw_streak.store(0, std::memory_order_relaxed);
        }
    }
    return false;
}

[[nodiscard]] inline u32 GetCurrentStage() {
    return g_current_stage.load(std::memory_order_acquire);
}

[[nodiscard]] inline u32 GetLastFrameDraws() {
    return g_last_frame_draws.load(std::memory_order_relaxed);
}

} // namespace Common::TasStage
