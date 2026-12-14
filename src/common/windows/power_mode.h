// SPDX-FileCopyrightText: Copyright 2026 FritCheeLii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

namespace Common::Windows {

enum class ActivePowerKind {
    Unknown,
    PowerSaver,
    Balanced,
    HighPerf,
    UltimatePerf,
};

ActivePowerKind GetActivePowerPlanKind();
std::string GetActivePowerPlanName();
bool IsTurboPowerActive();
bool EnterTurboPowerMode();
void LeaveTurboPowerMode();

bool IsGameDvrOptimized();
bool SetGameDvrOptimized(bool optimize);
bool IsSelfFsoDpiDisabled();
bool SetSelfFsoDpiDisabled(bool disable);
bool IsVbsRegistryEnabled();
bool IsHagsRegistryEnabled();

} // namespace Common::Windows
