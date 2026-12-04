#include "config/Config.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <string>

#include "core/Items.h"
#include "core/State.h"

namespace {
    std::wstring IniPath() {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring p = path;
        p = p.substr(0, p.find_last_of(L"\\/") + 1);
        return p + L"config.ini";
    }

    int ReadInt(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int def, int lo, int hi) {
        const int v = static_cast<int>(GetPrivateProfileIntW(section, key, def, ini.c_str()));
        return std::clamp(v, lo, hi);
    }

    void WriteInt(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int value) {
        WritePrivateProfileStringW(section, key, std::to_wstring(value).c_str(), ini.c_str());
    }

    float ReadFloat(const std::wstring& ini, const wchar_t* section, const wchar_t* key, float def, float lo, float hi) {
        wchar_t text[32] = {};
        GetPrivateProfileStringW(section, key, L"", text, static_cast<DWORD>(std::size(text)), ini.c_str());
        wchar_t*    end   = nullptr;
        const float value = std::wcstof(text, &end);
        if (end == text || !std::isfinite(value)) return def;
        return limits::Snap(value, lo, hi);
    }

    void WriteFloat(const std::wstring& ini, const wchar_t* section, const wchar_t* key, float value) {
        wchar_t text[32];
        std::swprintf(text, std::size(text), L"%.1f", static_cast<double>(value));
        WritePrivateProfileStringW(section, key, text, ini.c_str());
    }

    void DeleteKey(const std::wstring& ini, const wchar_t* section, const wchar_t* key) {
        WritePrivateProfileStringW(section, key, nullptr, ini.c_str());
    }
}

namespace config {
    void Load() {
        const std::wstring ini = IniPath();
        const Settings d;
        Settings s;
        using namespace limits;

        state::leftKey  = ReadInt(ini, L"Left", L"Key", 0, 0, 0xFE);
        state::rightKey = ReadInt(ini, L"Right", L"Key", 0, 0, 0xFE);

        const int legacyNoHitDelay = ReadInt(ini, L"Left", L"NoHitDelay", d.noHitDelay, 0, 1);
        s.noHitDelay = ReadInt(ini, L"General", L"NoHitDelay", legacyNoHitDelay, 0, 1) != 0;

        s.leftEnabled         = ReadInt(ini, L"Left", L"Enabled", d.leftEnabled, 0, 1) != 0;
        s.leftMinCps          = ReadFloat(ini, L"Left", L"MinCps", d.leftMinCps, kMinCps, kMaxCps);
        s.leftMaxCps          = ReadFloat(ini, L"Left", L"MaxCps", d.leftMaxCps, kMinCps, kMaxCps);
        s.jitter              = ReadInt(ini, L"Left", L"Jitter", d.jitter, 0, 1) != 0;
        s.jitterStrength      = ReadFloat(ini, L"Left", L"JitterStrength", d.jitterStrength, kMinJitter, kMaxJitter);
        s.inventory           = ReadInt(ini, L"Left", L"Inventory", d.inventory, 0, 1) != 0;
        s.allowBreakingBlocks = ReadInt(ini, L"Left", L"AllowBreakingBlocks", d.allowBreakingBlocks, 0, 1) != 0;

        s.rightEnabled        = ReadInt(ini, L"Right", L"Enabled", d.rightEnabled, 0, 1) != 0;
        s.rightMinCps         = ReadFloat(ini, L"Right", L"MinCps", d.rightMinCps, kMinCps, kMaxCps);
        s.rightMaxCps         = ReadFloat(ini, L"Right", L"MaxCps", d.rightMaxCps, kMinCps, kMaxCps);
        s.itemFilter          = ReadInt(ini, L"Right", L"ItemFilter", d.itemFilter, 0, 1) != 0;
        s.itemMask            = static_cast<uint8_t>(ReadInt(ini, L"Right", L"ItemMask", d.itemMask, 0, (1 << items::kCategoryCount) - 1));

        if (s.leftMaxCps < s.leftMinCps)   std::swap(s.leftMinCps, s.leftMaxCps);
        if (s.rightMaxCps < s.rightMinCps) std::swap(s.rightMinCps, s.rightMaxCps);

        state::SetSettings(s);
    }

    void Save() {
        const std::wstring ini = IniPath();
        const Settings s = state::GetSettings();

        DeleteKey(ini, L"General", L"ToggleKey");
        DeleteKey(ini, L"Left", L"NoHitDelay");
        WriteInt(ini, L"General", L"NoHitDelay", s.noHitDelay);

        WriteInt(ini, L"Left", L"Key", state::leftKey);
        WriteInt(ini, L"Right", L"Key", state::rightKey);

        WriteInt(ini, L"Left", L"Enabled", s.leftEnabled);
        WriteFloat(ini, L"Left", L"MinCps", s.leftMinCps);
        WriteFloat(ini, L"Left", L"MaxCps", s.leftMaxCps);
        WriteInt(ini, L"Left", L"Jitter", s.jitter);
        WriteFloat(ini, L"Left", L"JitterStrength", s.jitterStrength);
        WriteInt(ini, L"Left", L"Inventory", s.inventory);
        WriteInt(ini, L"Left", L"AllowBreakingBlocks", s.allowBreakingBlocks);

        WriteInt(ini, L"Right", L"Enabled", s.rightEnabled);
        WriteFloat(ini, L"Right", L"MinCps", s.rightMinCps);
        WriteFloat(ini, L"Right", L"MaxCps", s.rightMaxCps);
        DeleteKey(ini, L"Right", L"Slots");
        DeleteKey(ini, L"Right", L"SlotMask");
        WriteInt(ini, L"Right", L"ItemFilter", s.itemFilter);
        WriteInt(ini, L"Right", L"ItemMask", s.itemMask);
    }
}
