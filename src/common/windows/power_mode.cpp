// SPDX-FileCopyrightText: Copyright 2026 FritCheeLii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "common/windows/power_mode.h"

namespace Common::Windows {

namespace {

// Known Windows Power Plan GUIDs (from Microsoft powercfg documentation).
constexpr GUID kPowerSaverGuid = {
    0xa1841308, 0x3541, 0x4fab, {0xbc, 0x81, 0xf7, 0x15, 0x56, 0xf2, 0x0b, 0x4a}};
constexpr GUID kBalancedGuid = {
    0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};
constexpr GUID kHighPerfGuid = {
    0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}};
constexpr GUID kUltimatePerfGuid = {
    0xe9a42b02, 0xd5df, 0x448d, {0xaa, 0x00, 0x03, 0xf1, 0x47, 0x49, 0xeb, 0x61}};

constexpr DWORD kAccessScheme = 16; // ACCESS_SCHEME from powrprof.h

using FnPowerGetActiveScheme = DWORD(WINAPI*)(HKEY, GUID**);
using FnPowerSetActiveScheme = DWORD(WINAPI*)(HKEY, const GUID*);
using FnPowerEnumerate = DWORD(WINAPI*)(HKEY, const GUID*, const GUID*, ULONG, ULONG, UCHAR*, DWORD*);
using FnPowerReadFriendlyName = DWORD(WINAPI*)(HKEY, const GUID*, const GUID*, const GUID*, UCHAR*, DWORD*);

struct PowrProfApi {
    HMODULE mod = nullptr;
    FnPowerGetActiveScheme get_active = nullptr;
    FnPowerSetActiveScheme set_active = nullptr;
    FnPowerEnumerate enumerate = nullptr;
    FnPowerReadFriendlyName read_name = nullptr;

    bool Load() {
        if (mod != nullptr) {
            return get_active != nullptr && set_active != nullptr;
        }
        mod = LoadLibraryW(L"powrprof.dll");
        if (mod == nullptr) {
            return false;
        }
        get_active = reinterpret_cast<FnPowerGetActiveScheme>(
            reinterpret_cast<void*>(GetProcAddress(mod, "PowerGetActiveScheme")));
        set_active = reinterpret_cast<FnPowerSetActiveScheme>(
            reinterpret_cast<void*>(GetProcAddress(mod, "PowerSetActiveScheme")));
        enumerate = reinterpret_cast<FnPowerEnumerate>(
            reinterpret_cast<void*>(GetProcAddress(mod, "PowerEnumerate")));
        read_name = reinterpret_cast<FnPowerReadFriendlyName>(
            reinterpret_cast<void*>(GetProcAddress(mod, "PowerReadFriendlyName")));
        return get_active != nullptr && set_active != nullptr;
    }
};

std::mutex g_power_mutex;
PowrProfApi g_powr;
bool g_has_saved_guid = false;
GUID g_saved_guid{};
bool g_turbo_engaged = false;

bool GuidEquals(const GUID& a, const GUID& b) {
    return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}

std::string WideToUtf8(const wchar_t* wstr, int wchar_len) {
    if (wstr == nullptr || wchar_len <= 0) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, wchar_len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, wchar_len, out.data(), needed, nullptr, nullptr);
    while (!out.empty() && out.back() == '\0') {
        out.pop_back();
    }
    return out;
}

std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string ReadFriendlyNameLocked(const GUID& scheme_guid) {
    if (!g_powr.read_name) {
        return {};
    }
    DWORD size = 0;
    if (g_powr.read_name(nullptr, &scheme_guid, nullptr, nullptr, nullptr, &size) != ERROR_SUCCESS ||
        size < sizeof(wchar_t)) {
        return {};
    }
    std::string buf(size + sizeof(wchar_t), '\0');
    if (g_powr.read_name(nullptr, &scheme_guid, nullptr, nullptr,
                        reinterpret_cast<UCHAR*>(buf.data()), &size) != ERROR_SUCCESS) {
        return {};
    }
    const auto* wptr = reinterpret_cast<const wchar_t*>(buf.data());
    const int wchars = static_cast<int>(size / sizeof(wchar_t));
    return WideToUtf8(wptr, wchars);
}

ActivePowerKind ClassifyGuidAndName(const GUID& guid, const std::string& name) {
    if (GuidEquals(guid, kUltimatePerfGuid)) {
        return ActivePowerKind::UltimatePerf;
    }
    if (GuidEquals(guid, kHighPerfGuid)) {
        return ActivePowerKind::HighPerf;
    }
    if (GuidEquals(guid, kBalancedGuid)) {
        return ActivePowerKind::Balanced;
    }
    if (GuidEquals(guid, kPowerSaverGuid)) {
        return ActivePowerKind::PowerSaver;
    }
    const std::string low = ToLowerAscii(name);
    if (low.find("ultimate") != std::string::npos ||
        low.find("desempenho maximo") != std::string::npos ||
        low.find("desempenho m") != std::string::npos) {
        return ActivePowerKind::UltimatePerf;
    }
    if (low.find("high performance") != std::string::npos ||
        low.find("alto desempenho") != std::string::npos) {
        return ActivePowerKind::HighPerf;
    }
    if (low.find("balanced") != std::string::npos ||
        low.find("equilibrado") != std::string::npos) {
        return ActivePowerKind::Balanced;
    }
    if (low.find("power saver") != std::string::npos ||
        low.find("economia") != std::string::npos) {
        return ActivePowerKind::PowerSaver;
    }
    return ActivePowerKind::Unknown;
}

bool FindBestTurboSchemeLocked(GUID& out_guid) {
    if (!g_powr.enumerate) {
        return false;
    }
    GUID best_high{};
    bool has_high = false;

    for (ULONG index = 0; index < 64; ++index) {
        GUID guid{};
        DWORD buf_size = sizeof(GUID);
        const DWORD rc = g_powr.enumerate(nullptr, nullptr, nullptr, kAccessScheme, index,
                                          reinterpret_cast<UCHAR*>(&guid), &buf_size);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc != ERROR_SUCCESS) {
            continue;
        }
        const std::string name = ReadFriendlyNameLocked(guid);
        const ActivePowerKind kind = ClassifyGuidAndName(guid, name);
        if (kind == ActivePowerKind::UltimatePerf) {
            out_guid = guid;
            return true;
        }
        if (kind == ActivePowerKind::HighPerf && !has_high) {
            best_high = guid;
            has_high = true;
        }
    }
    if (has_high) {
        out_guid = best_high;
        return true;
    }
    return false;
}

} // namespace

ActivePowerKind GetActivePowerPlanKind() {
    std::lock_guard lock(g_power_mutex);
    if (!g_powr.Load()) {
        return ActivePowerKind::Unknown;
    }
    GUID* active_guid = nullptr;
    if (g_powr.get_active(nullptr, &active_guid) != ERROR_SUCCESS || active_guid == nullptr) {
        return ActivePowerKind::Unknown;
    }
    const GUID guid_copy = *active_guid;
    LocalFree(active_guid);
    const std::string name = ReadFriendlyNameLocked(guid_copy);
    return ClassifyGuidAndName(guid_copy, name);
}

std::string GetActivePowerPlanName() {
    std::lock_guard lock(g_power_mutex);
    if (!g_powr.Load()) {
        return {};
    }
    GUID* active_guid = nullptr;
    if (g_powr.get_active(nullptr, &active_guid) != ERROR_SUCCESS || active_guid == nullptr) {
        return {};
    }
    const GUID guid_copy = *active_guid;
    LocalFree(active_guid);
    return ReadFriendlyNameLocked(guid_copy);
}

bool IsTurboPowerActive() {
    const ActivePowerKind kind = GetActivePowerPlanKind();
    if (kind == ActivePowerKind::UltimatePerf || kind == ActivePowerKind::HighPerf) {
        return true;
    }
    std::lock_guard lock(g_power_mutex);
    return g_turbo_engaged;
}

bool EnterTurboPowerMode() {
    std::lock_guard lock(g_power_mutex);
    if (!g_powr.Load()) {
        return false;
    }

    GUID* cur_guid = nullptr;
    if (g_powr.get_active(nullptr, &cur_guid) == ERROR_SUCCESS && cur_guid != nullptr) {
        if (!g_has_saved_guid) {
            g_saved_guid = *cur_guid;
            g_has_saved_guid = true;
        }
        const std::string cur_name = ReadFriendlyNameLocked(*cur_guid);
        const ActivePowerKind cur_kind = ClassifyGuidAndName(*cur_guid, cur_name);
        LocalFree(cur_guid);

        if (cur_kind == ActivePowerKind::UltimatePerf || cur_kind == ActivePowerKind::HighPerf) {
            SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
            g_turbo_engaged = true;
            return true;
        }
    }

    GUID target_guid{};
    if (!FindBestTurboSchemeLocked(target_guid)) {
        target_guid = kHighPerfGuid;
    }

    DWORD rc = g_powr.set_active(nullptr, &target_guid);
    if (rc != ERROR_SUCCESS && !GuidEquals(target_guid, kHighPerfGuid)) {
        rc = g_powr.set_active(nullptr, &kHighPerfGuid);
    }
    if (rc == ERROR_SUCCESS) {
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
        g_turbo_engaged = true;
        return true;
    }
    return false;
}

void LeaveTurboPowerMode() {
    std::lock_guard lock(g_power_mutex);
    if (g_has_saved_guid && g_powr.Load()) {
        g_powr.set_active(nullptr, &g_saved_guid);
    }
    g_has_saved_guid = false;
    g_turbo_engaged = false;

    if (const char* prio = std::getenv("FRITCHEELII_ABOVE_NORMAL");
        prio == nullptr || prio[0] != '0') {
        SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    } else {
        SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
    }
}

namespace {

bool ReadDword(HKEY root, const wchar_t* subkey, const wchar_t* value_name, DWORD& out_val) {
    HKEY hkey = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hkey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD data = 0;
    DWORD size = sizeof(data);
    const LONG rc = RegQueryValueExW(hkey, value_name, nullptr, &type,
                                     reinterpret_cast<LPBYTE>(&data), &size);
    RegCloseKey(hkey);
    if (rc == ERROR_SUCCESS && type == REG_DWORD) {
        out_val = data;
        return true;
    }
    return false;
}

bool WriteHkcuDword(const wchar_t* subkey, const wchar_t* value_name, DWORD val) {
    HKEY hkey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, nullptr, &hkey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const LONG rc = RegSetValueExW(hkey, value_name, 0, REG_DWORD,
                                   reinterpret_cast<const BYTE*>(&val), sizeof(val));
    RegCloseKey(hkey);
    return rc == ERROR_SUCCESS;
}

std::wstring GetSelfExePathW() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        if (buf.size() >= 32768) {
            return {};
        }
        buf.resize(buf.size() * 2);
    }
}

constexpr const wchar_t* kGameBarKey = L"Software\\Microsoft\\GameBar";
constexpr const wchar_t* kGameDvrKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR";
constexpr const wchar_t* kGameConfigKey = L"System\\GameConfigStore";
constexpr const wchar_t* kAppCompatKey =
    L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";

} // namespace

bool IsGameDvrOptimized() {
    DWORD gm = 1;
    ReadDword(HKEY_CURRENT_USER, kGameBarKey, L"AutoGameModeEnabled", gm);
    DWORD app_cap = 1;
    DWORD dvr_en = 1;
    const bool has_cap = ReadDword(HKEY_CURRENT_USER, kGameDvrKey, L"AppCaptureEnabled", app_cap);
    const bool has_dvr = ReadDword(HKEY_CURRENT_USER, kGameConfigKey, L"GameDVR_Enabled", dvr_en);
    return (gm == 1) && has_cap && (app_cap == 0) && has_dvr && (dvr_en == 0);
}

bool SetGameDvrOptimized(bool optimize) {
    if (optimize) {
        const bool ok1 = WriteHkcuDword(kGameBarKey, L"AutoGameModeEnabled", 1);
        const bool ok2 = WriteHkcuDword(kGameBarKey, L"AllowAutoGameMode", 1);
        const bool ok3 = WriteHkcuDword(kGameDvrKey, L"AppCaptureEnabled", 0);
        const bool ok4 = WriteHkcuDword(kGameConfigKey, L"GameDVR_Enabled", 0);
        return ok1 && ok2 && ok3 && ok4;
    }
    const bool ok1 = WriteHkcuDword(kGameDvrKey, L"AppCaptureEnabled", 1);
    const bool ok2 = WriteHkcuDword(kGameConfigKey, L"GameDVR_Enabled", 1);
    return ok1 && ok2;
}

bool IsSelfFsoDpiDisabled() {
    const std::wstring exe = GetSelfExePathW();
    if (exe.empty()) {
        return false;
    }
    HKEY hkey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppCompatKey, 0, KEY_READ, &hkey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG rc = RegQueryValueExW(hkey, exe.c_str(), nullptr, &type, nullptr, &size);
    if (rc != ERROR_SUCCESS || type != REG_SZ || size < sizeof(wchar_t)) {
        RegCloseKey(hkey);
        return false;
    }
    std::wstring val(size / sizeof(wchar_t), L'\0');
    rc = RegQueryValueExW(hkey, exe.c_str(), nullptr, &type,
                          reinterpret_cast<LPBYTE>(val.data()), &size);
    RegCloseKey(hkey);
    if (rc != ERROR_SUCCESS) {
        return false;
    }
    return val.find(L"DISABLEDXMAXIMIZEDWINDOWEDMODE") != std::wstring::npos;
}

bool SetSelfFsoDpiDisabled(bool disable) {
    const std::wstring exe = GetSelfExePathW();
    if (exe.empty()) {
        return false;
    }
    HKEY hkey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppCompatKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_READ | KEY_SET_VALUE, nullptr, &hkey, nullptr) != ERROR_SUCCESS) {
        return false;
    }

    std::vector<std::wstring> tokens;
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExW(hkey, exe.c_str(), nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        type == REG_SZ && size >= sizeof(wchar_t)) {
        std::wstring cur(size / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(hkey, exe.c_str(), nullptr, &type,
                             reinterpret_cast<LPBYTE>(cur.data()), &size) == ERROR_SUCCESS) {
            while (!cur.empty() && cur.back() == L'\0') {
                cur.pop_back();
            }
            std::wistringstream iss(cur);
            std::wstring tok;
            while (iss >> tok) {
                if (tok != L"~" && tok != L"DISABLEDXMAXIMIZEDWINDOWEDMODE" &&
                    tok != L"HIGHDPIAWARE") {
                    tokens.push_back(tok);
                }
            }
        }
    }

    LONG rc = ERROR_SUCCESS;
    if (disable) {
        std::wstring out = L"~ DISABLEDXMAXIMIZEDWINDOWEDMODE HIGHDPIAWARE";
        for (const auto& t : tokens) {
            out += L' ';
            out += t;
        }
        const DWORD bytes = static_cast<DWORD>((out.size() + 1) * sizeof(wchar_t));
        rc = RegSetValueExW(hkey, exe.c_str(), 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(out.c_str()), bytes);
    } else if (!tokens.empty()) {
        std::wstring out = L"~";
        for (const auto& t : tokens) {
            out += L' ';
            out += t;
        }
        const DWORD bytes = static_cast<DWORD>((out.size() + 1) * sizeof(wchar_t));
        rc = RegSetValueExW(hkey, exe.c_str(), 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(out.c_str()), bytes);
    } else {
        rc = RegDeleteValueW(hkey, exe.c_str());
        if (rc == ERROR_FILE_NOT_FOUND) {
            rc = ERROR_SUCCESS;
        }
    }
    RegCloseKey(hkey);
    return rc == ERROR_SUCCESS;
}

bool IsVbsRegistryEnabled() {
    DWORD vbs = 0;
    DWORD hvci = 0;
    const bool has_vbs = ReadDword(HKEY_LOCAL_MACHINE,
                                   L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard",
                                   L"EnableVirtualizationBasedSecurity", vbs);
    const bool has_hvci = ReadDword(
        HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity",
        L"Enabled", hvci);
    return (has_vbs && vbs == 1) || (has_hvci && hvci == 1);
}

bool IsHagsRegistryEnabled() {
    DWORD hags = 0;
    return ReadDword(HKEY_LOCAL_MACHINE,
                     L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
                     L"HwSchMode", hags) &&
           hags == 2;
}

} // namespace Common::Windows
