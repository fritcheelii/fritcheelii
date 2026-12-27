// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-FileCopyrightText: Copyright 2021 yuzu Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <fmt/ranges.h>

#include "common/fs/file.h"
#include "common/fs/fs_types.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/settings.h"
#include "common/tas_stage.h"
#include "input_common/drivers/tas_input.h"

namespace InputCommon::TasInput {

static bool IsRealtimeTasEnabled() {
    static const bool enabled = [] {
        const char* env = std::getenv("FRITCHEELII_TAS_REALTIME");
        return env == nullptr || env[0] != '0';
    }();
    return enabled;
}

enum class Tas::TasAxis : u8 {
    StickX,
    StickY,
    SubstickX,
    SubstickY,
    Undefined,
};

// Supported keywords and buttons from a TAS file
constexpr std::array<std::pair<std::string_view, TasButton>, 18> text_to_tas_button = {
    std::pair{"KEY_A", TasButton::BUTTON_A},
    {"KEY_B", TasButton::BUTTON_B},
    {"KEY_X", TasButton::BUTTON_X},
    {"KEY_Y", TasButton::BUTTON_Y},
    {"KEY_LSTICK", TasButton::STICK_L},
    {"KEY_RSTICK", TasButton::STICK_R},
    {"KEY_L", TasButton::TRIGGER_L},
    {"KEY_R", TasButton::TRIGGER_R},
    {"KEY_PLUS", TasButton::BUTTON_PLUS},
    {"KEY_MINUS", TasButton::BUTTON_MINUS},
    {"KEY_DLEFT", TasButton::BUTTON_LEFT},
    {"KEY_DUP", TasButton::BUTTON_UP},
    {"KEY_DRIGHT", TasButton::BUTTON_RIGHT},
    {"KEY_DDOWN", TasButton::BUTTON_DOWN},
    {"KEY_SL", TasButton::BUTTON_SL},
    {"KEY_SR", TasButton::BUTTON_SR},
    // These buttons are disabled to avoid TAS input from activating hotkeys
    // {"KEY_CAPTURE", TasButton::BUTTON_CAPTURE},
    // {"KEY_HOME", TasButton::BUTTON_HOME},
    {"KEY_ZL", TasButton::TRIGGER_ZL},
    {"KEY_ZR", TasButton::TRIGGER_ZR},
};

Tas::Tas(std::string input_engine_) : InputEngine(std::move(input_engine_)) {
    for (size_t player_index = 0; player_index < PLAYER_NUMBER; player_index++) {
        PadIdentifier identifier{
            .guid = Common::UUID{},
            .port = player_index,
            .pad = 0,
        };
        PreSetController(identifier);
    }
    ClearInput();
    if (!Settings::values.tas_enable) {
        needs_reset = true;
        return;
    }
    LoadTasFiles();
}

Tas::~Tas() {
    Stop();
}

void Tas::LoadTasFiles() {
    script_length = 0;
    is_v2_script = false;
    for (size_t s = 0; s < MAX_TAS_STAGES; s++) {
        stage_events[s].clear();
        stage_end_tick[s] = 0;
    }
    for (size_t i = 0; i < commands.size(); i++) {
        LoadTasFile(i, 0);
        if (!is_v2_script && commands[i].size() > script_length) {
            script_length = commands[i].size();
        }
    }
    if (is_v2_script) {
        script_length = stage_end_tick[0] + stage_end_tick[1];
        LOG_INFO(Input, "TAS v2 loaded! stage0={} ticks, stage1={} ticks, total={}",
                 stage_end_tick[0], stage_end_tick[1], script_length);
    }
}

void Tas::LoadTasFile(size_t player_index, size_t file_index) {
    commands[player_index].clear();

    std::string file = Common::FS::ReadStringFromFile(
        Common::FS::GetEdenPath(Common::FS::EdenPath::TASDir) /
            fmt::format("script{}-{}.txt", file_index, player_index + 1),
        Common::FS::FileType::BinaryFile);
    if (file.empty()) {
        return;
    }

    if (player_index == 0 && (file.find("FRITCHEELII_TAS v2") != std::string::npos ||
                              (file.size() >= 2 && file[0] == 'S' && file[1] == ' '))) {
        is_v2_script = true;
        std::istringstream command_line(file);
        std::string line;
        while (std::getline(command_line, line, '\n')) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty() || line[0] == '#') {
                continue;
            }
            std::vector<std::string> seg_list;
            std::istringstream line_stream(line);
            std::string segment;
            while (std::getline(line_stream, segment, ' ')) {
                if (!segment.empty()) {
                    seg_list.push_back(std::move(segment));
                }
            }
            if (seg_list.size() < 4 || seg_list[0] != "S") {
                continue;
            }
            try {
                const size_t st = static_cast<size_t>(std::stoul(seg_list[1]));
                const size_t tk = static_cast<size_t>(std::stoull(seg_list[2]));
                if (st >= MAX_TAS_STAGES) {
                    continue;
                }
                if (seg_list[3] == "END") {
                    if (tk > stage_end_tick[st]) {
                        stage_end_tick[st] = tk;
                    }
                    continue;
                }
                TASCommand cmd{};
                if (seg_list[3] != "NONE") {
                    cmd.buttons = ReadCommandButtons(seg_list[3]);
                }
                if (seg_list.size() >= 5) {
                    cmd.l_axis = ReadCommandAxis(seg_list[4]);
                }
                if (seg_list.size() >= 6) {
                    cmd.r_axis = ReadCommandAxis(seg_list[5]);
                }
                stage_events[st].push_back(StageEvent{tk, cmd});
                if (tk + 1 > stage_end_tick[st]) {
                    stage_end_tick[st] = tk + 1;
                }
            } catch (const std::exception&) {
                LOG_ERROR(Input, "Invalid TAS v2 line: '{}'", line);
            }
        }
        return;
    }

    if (is_v2_script) {
        return;
    }

    std::istringstream command_line(file);
    std::string line;
    int frame_no = 0;
    while (std::getline(command_line, line, '\n')) {
        if (line.empty()) {
            continue;
        }

        std::vector<std::string> seg_list;
        {
            std::istringstream line_stream(line);
            std::string segment;
            while (std::getline(line_stream, segment, ' ')) {
                seg_list.push_back(std::move(segment));
            }
        }

        if (seg_list.size() < 4) {
            continue;
        }

        try {
            const auto num_frames = std::stoi(seg_list[0]);
            while (frame_no < num_frames) {
                commands[player_index].emplace_back();
                frame_no++;
            }
        } catch (const std::invalid_argument&) {
            LOG_ERROR(Input, "Invalid argument: '{}' at command {}", seg_list[0], frame_no);
        } catch (const std::out_of_range&) {
            LOG_ERROR(Input, "Out of range: '{}' at command {}", seg_list[0], frame_no);
        }

        TASCommand command = {
            .buttons = ReadCommandButtons(seg_list[1]),
            .l_axis = ReadCommandAxis(seg_list[2]),
            .r_axis = ReadCommandAxis(seg_list[3]),
        };
        commands[player_index].push_back(command);
        frame_no++;
    }
    LOG_INFO(Input, "TAS file loaded! {} frames", frame_no);
}

void Tas::WriteTasFile(std::u8string_view file_name) {
    std::string output_text;
    const bool has_v2 =
        IsRealtimeTasEnabled() && (record_stage_end_tick[0] > 0 || record_stage_end_tick[1] > 0);
    if (has_v2) {
        output_text += "# FRITCHEELII_TAS v2 (S <stage> <tick_60hz> <buttons|END> <lx;ly> <rx;ry>)\n";
        for (size_t s = 0; s < MAX_TAS_STAGES; s++) {
            if (record_stage_end_tick[s] == 0 && record_stage_events[s].empty()) {
                continue;
            }
            for (const auto& ev : record_stage_events[s]) {
                output_text +=
                    fmt::format("S {} {} {} {} {}\n", s, ev.tick,
                                WriteCommandButtons(ev.cmd.buttons),
                                WriteCommandAxis(ev.cmd.l_axis),
                                WriteCommandAxis(ev.cmd.r_axis));
            }
            output_text += fmt::format("S {} {} END 0;0 0;0\n", s, record_stage_end_tick[s]);
        }
    } else {
        for (size_t frame = 0; frame < record_commands.size(); frame++) {
            const TASCommand& line = record_commands[frame];
            output_text += fmt::format("{} {} {} {}\n", frame, WriteCommandButtons(line.buttons),
                                       WriteCommandAxis(line.l_axis),
                                       WriteCommandAxis(line.r_axis));
        }
    }

    const auto tas_file_name = Common::FS::GetEdenPath(Common::FS::EdenPath::TASDir) / file_name;
    const auto bytes_written =
        Common::FS::WriteStringToFile(tas_file_name, Common::FS::FileType::TextFile, output_text);
    if (bytes_written == output_text.size()) {
        LOG_INFO(Input, "TAS file written to file! (v2={})", has_v2);
    } else {
        LOG_ERROR(Input, "Writing the TAS-file has failed! {} / {} bytes written", bytes_written,
                  output_text.size());
    }
}

void Tas::RecordInput(u64 buttons, TasAnalog left_axis, TasAnalog right_axis) {
    last_input = {
        .buttons = buttons,
        .l_axis = left_axis,
        .r_axis = right_axis,
    };
}

std::tuple<TasState, size_t, std::array<size_t, PLAYER_NUMBER>> Tas::GetStatus() const {
    TasState state;
    std::array<size_t, PLAYER_NUMBER> lengths{0};
    if (is_recording) {
        lengths[0] = IsRealtimeTasEnabled()
                         ? (record_stage_end_tick[0] + record_stage_end_tick[1])
                         : record_commands.size();
        return {TasState::Recording, lengths[0], lengths};
    }

    if (is_running) {
        state = TasState::Running;
    } else {
        state = TasState::Stopped;
    }

    if (is_v2_script) {
        lengths[0] = script_length;
        return {state, current_command, lengths};
    }

    for (size_t i = 0; i < PLAYER_NUMBER; i++) {
        lengths[i] = commands[i].size();
    }

    return {state, current_command, lengths};
}

void Tas::UpdateThread() {
    if (!Settings::values.tas_enable) {
        if (is_running) {
            Stop();
        }
        return;
    }

    const size_t detected_stage =
        (std::min)(static_cast<size_t>(Common::TasStage::GetCurrentStage()), MAX_TAS_STAGES - 1);
    if (detected_stage > last_logged_stage) {
        last_logged_stage = detected_stage;
        LOG_INFO(Input, "FRITCHEELII_TAS_STAGE: stage={} draws={}", detected_stage,
                 Common::TasStage::GetLastFrameDraws());
    }

    if (is_recording) {
        if (!IsRealtimeTasEnabled()) {
            record_commands.push_back(last_input);
        } else {
            const auto now = std::chrono::steady_clock::now();
            if (!record_clock_started) {
                record_start_time = now;
                record_clock_started = true;
                active_stage = detected_stage;
            }
            const auto elapsed_us =
                std::chrono::duration_cast<std::chrono::microseconds>(now - record_start_time)
                    .count();
            size_t tick =
                elapsed_us > 0 ? static_cast<size_t>((elapsed_us * 60) / 1'000'000) : 0;
            if (detected_stage > active_stage) {
                record_stage_end_tick[active_stage] = tick;
                active_stage = detected_stage;
                record_start_time = now;
                has_last_recorded_input = false;
                tick = 0;
                LOG_INFO(Input, "FRITCHEELII_TAS_STAGE: stage={} draws={} (recording)",
                         active_stage, Common::TasStage::GetLastFrameDraws());
            }
            const bool changed = !has_last_recorded_input ||
                                 last_input.buttons != last_recorded_input.buttons ||
                                 std::abs(last_input.l_axis.x - last_recorded_input.l_axis.x) > 0.01f ||
                                 std::abs(last_input.l_axis.y - last_recorded_input.l_axis.y) > 0.01f ||
                                 std::abs(last_input.r_axis.x - last_recorded_input.r_axis.x) > 0.01f ||
                                 std::abs(last_input.r_axis.y - last_recorded_input.r_axis.y) > 0.01f;
            if (changed) {
                record_stage_events[active_stage].push_back(StageEvent{tick, last_input});
                last_recorded_input = last_input;
                has_last_recorded_input = true;
            }
            record_stage_end_tick[active_stage] = tick + 1;
        }
    }
    if (needs_reset) {
        current_command = 0;
        active_stage = 0;
        playback_clock_started = false;
        needs_reset = false;
        LoadTasFiles();
        LOG_DEBUG(Input, "tas_reset done");
    }

    if (!is_running) {
        ClearInput();
        return;
    }

    if (is_v2_script) {
        const auto now = std::chrono::steady_clock::now();
        if (!playback_clock_started) {
            playback_start_time = now;
            playback_clock_started = true;
            active_stage = 0;
        }
        if (detected_stage > active_stage && stage_end_tick[detected_stage] > 0) {
            active_stage = detected_stage;
            playback_start_time = now;
            playback_clock_started = true;
            LOG_INFO(Input, "FRITCHEELII_TAS_STAGE: stage={} draws={} (playback synced)",
                     active_stage, Common::TasStage::GetLastFrameDraws());
        }
        const auto elapsed_us =
            std::chrono::duration_cast<std::chrono::microseconds>(now - playback_start_time)
                .count();
        const size_t tick =
            elapsed_us > 0 ? static_cast<size_t>((elapsed_us * 60) / 1'000'000) : 0;
        current_command = active_stage == 0 ? tick : stage_end_tick[0] + tick;

        if (active_stage == 0 && stage_end_tick[1] > 0 && tick >= stage_end_tick[0]) {
            // Anti-fail stage barrier: hold neutral until Stage 1 (3D gameplay) is detected.
            ClearInput();
            return;
        }

        const bool stage_done =
            (active_stage == 1 && tick >= stage_end_tick[1]) ||
            (active_stage == 0 && stage_end_tick[1] == 0 && tick >= stage_end_tick[0]);
        if (stage_done) {
            LOG_INFO(Input, "FRITCHEELII_TAS_PLAY_COMPLETE: stage={} ticks={}", active_stage,
                     script_length);
            is_running = Settings::values.tas_loop.GetValue();
            playback_clock_started = false;
            active_stage = 0;
            if (!is_running) {
                playback_finished_flag.store(true, std::memory_order_release);
            }
            current_command = 0;
            ClearInput();
            return;
        }

        TASCommand command{};
        const auto& evs = stage_events[active_stage];
        for (const auto& ev : evs) {
            if (ev.tick <= tick) {
                command = ev.cmd;
            } else {
                break;
            }
        }
        PadIdentifier identifier{
            .guid = Common::UUID{},
            .port = 0,
            .pad = 0,
        };
        for (std::size_t i = 0; i < sizeof(command.buttons) * 8; ++i) {
            const bool button_status = (command.buttons & (1LLU << i)) != 0;
            SetButton(identifier, static_cast<int>(i), button_status);
        }
        SetTasAxis(identifier, TasAxis::StickX, command.l_axis.x);
        SetTasAxis(identifier, TasAxis::StickY, command.l_axis.y);
        SetTasAxis(identifier, TasAxis::SubstickX, command.r_axis.x);
        SetTasAxis(identifier, TasAxis::SubstickY, command.r_axis.y);
        return;
    }

    size_t frame = 0;
    if (!IsRealtimeTasEnabled()) {
        frame = current_command++;
    } else {
        const auto now = std::chrono::steady_clock::now();
        if (!playback_clock_started) {
            playback_start_time = now;
            playback_clock_started = true;
            current_command = 0;
        } else {
            const auto elapsed_us =
                std::chrono::duration_cast<std::chrono::microseconds>(now - playback_start_time)
                    .count();
            current_command =
                elapsed_us > 0 ? static_cast<size_t>((elapsed_us * 60) / 1'000'000) : 0;
        }
        frame = current_command;
    }
    if (frame < script_length) {
        LOG_DEBUG(Input, "Playing TAS {}/{}", frame, script_length);
        for (size_t player_index = 0; player_index < commands.size(); player_index++) {
            TASCommand command{};
            if (frame < commands[player_index].size()) {
                command = commands[player_index][frame];
            }

            PadIdentifier identifier{
                .guid = Common::UUID{},
                .port = player_index,
                .pad = 0,
            };
            for (std::size_t i = 0; i < sizeof(command.buttons) * 8; ++i) {
                const bool button_status = (command.buttons & (1LLU << i)) != 0;
                const int button = static_cast<int>(i);
                SetButton(identifier, button, button_status);
            }
            SetTasAxis(identifier, TasAxis::StickX, command.l_axis.x);
            SetTasAxis(identifier, TasAxis::StickY, command.l_axis.y);
            SetTasAxis(identifier, TasAxis::SubstickX, command.r_axis.x);
            SetTasAxis(identifier, TasAxis::SubstickY, command.r_axis.y);
        }
    } else {
        LOG_INFO(Input, "TAS playback finished ({} ticks, realtime={})", script_length,
                 IsRealtimeTasEnabled());
        is_running = Settings::values.tas_loop.GetValue();
        playback_clock_started = false;
        if (!is_running) {
            playback_finished_flag.store(true, std::memory_order_release);
        }
        LoadTasFiles();
        current_command = 0;
        ClearInput();
    }
}

void Tas::ClearInput() {
    ResetButtonState();
    ResetAnalogState();
}

TasAnalog Tas::ReadCommandAxis(const std::string& line) const {
    std::vector<std::string> seg_list;
    {
        std::istringstream line_stream(line);
        std::string segment;
        while (std::getline(line_stream, segment, ';')) {
            seg_list.push_back(std::move(segment));
        }
    }

    if (seg_list.size() < 2) {
        LOG_ERROR(Input, "Invalid axis data: '{}'", line);
        return {};
    }

    try {
        const float x = std::stof(seg_list.at(0)) / 32767.0f;
        const float y = std::stof(seg_list.at(1)) / 32767.0f;
        return {x, y};
    } catch (const std::invalid_argument&) {
        LOG_ERROR(Input, "Invalid argument: '{}'", line);
    } catch (const std::out_of_range&) {
        LOG_ERROR(Input, "Out of range: '{}'", line);
    }
    return {};
}

u64 Tas::ReadCommandButtons(const std::string& line) const {
    std::istringstream button_text(line);
    std::string button_line;
    u64 buttons = 0;
    while (std::getline(button_text, button_line, ';')) {
        for (const auto& [text, tas_button] : text_to_tas_button) {
            if (text == button_line) {
                buttons |= static_cast<u64>(tas_button);
                break;
            }
        }
    }
    return buttons;
}

std::string Tas::WriteCommandButtons(u64 buttons) const {
    std::string returns;
    for (const auto& [text_button, tas_button] : text_to_tas_button) {
        if ((buttons & static_cast<u64>(tas_button)) != 0) {
            returns += fmt::format("{};", text_button);
        }
    }
    return returns.empty() ? "NONE" : returns;
}

std::string Tas::WriteCommandAxis(TasAnalog analog) const {
    return fmt::format("{};{}", analog.x * 32767, analog.y * 32767);
}

void Tas::SetTasAxis(const PadIdentifier& identifier, TasAxis axis, f32 value) {
    SetAxis(identifier, static_cast<int>(axis), value);
}

void Tas::StartStop() {
    if (!Settings::values.tas_enable) {
        return;
    }
    if (is_running) {
        Stop();
    } else {
        active_stage = 0;
        playback_clock_started = false;
        playback_finished_flag.store(false, std::memory_order_release);
        is_running = true;
    }
}

void Tas::Stop() {
    is_running = false;
    active_stage = 0;
    playback_clock_started = false;
}

void Tas::Reset() {
    if (!Settings::values.tas_enable) {
        return;
    }
    needs_reset = true;
}

bool Tas::Record() {
    if (!Settings::values.tas_enable) {
        return true;
    }
    if (!is_recording) {
        record_commands.clear();
        for (size_t s = 0; s < MAX_TAS_STAGES; s++) {
            record_stage_events[s].clear();
            record_stage_end_tick[s] = 0;
        }
        active_stage = (std::min)(static_cast<size_t>(Common::TasStage::GetCurrentStage()),
                                  MAX_TAS_STAGES - 1);
        record_clock_started = false;
        has_last_recorded_input = false;
    }
    is_recording = !is_recording;
    return is_recording;
}

bool Tas::ConsumePlaybackFinished() {
    return playback_finished_flag.exchange(false, std::memory_order_acq_rel);
}

void Tas::SaveRecording(bool overwrite_file) {
    if (is_recording) {
        return;
    }
    if (record_commands.empty() && record_stage_end_tick[0] == 0 && record_stage_end_tick[1] == 0) {
        return;
    }
    WriteTasFile(u8"record.txt");
    if (overwrite_file) {
        WriteTasFile(u8"script0-1.txt");
    }
    needs_reset = true;
    record_commands.clear();
    for (size_t s = 0; s < MAX_TAS_STAGES; s++) {
        record_stage_events[s].clear();
        record_stage_end_tick[s] = 0;
    }
}

} // namespace InputCommon::TasInput
