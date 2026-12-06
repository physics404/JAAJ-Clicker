#include "config/Config.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

#include "core/Items.h"
#include "core/Profiles.h"
#include "core/State.h"

namespace {
    struct Place {
        std::wstring left;
        std::wstring right;
        std::wstring leftPrefix;
        std::wstring rightPrefix;
    };

    const Place kBasePlace{L"Left", L"Right", L"", L""};

    std::wstring IniPath() {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        std::wstring p = path;
        p = p.substr(0, p.find_last_of(L"\\/") + 1);
        return p + L"config.ini";
    }

    std::wstring ProfileSection(int index) {
        return L"Profile" + std::to_wstring(index + 1);
    }

    Place ProfilePlace(int index) {
        const std::wstring section = ProfileSection(index);
        return {section, section, L"Left", L"Right"};
    }

    int ReadInt(const std::wstring& ini, const std::wstring& section, const std::wstring& key, int def, int lo, int hi) {
        const int v = static_cast<int>(GetPrivateProfileIntW(section.c_str(), key.c_str(), def, ini.c_str()));
        return std::clamp(v, lo, hi);
    }

    uint8_t ReadMask(const std::wstring& ini, const std::wstring& section, const std::wstring& key, uint8_t def, int limit) {
        return static_cast<uint8_t>(ReadInt(ini, section, key, def, 0, 0xFF) & limit);
    }

    void SortRange(float& lo, float& hi) {
        if (hi < lo) std::swap(lo, hi);
    }

    bool ReadBool(const std::wstring& ini, const std::wstring& section, const std::wstring& key, bool def) {
        return ReadInt(ini, section, key, def, 0, 1) != 0;
    }

    void WriteText(const std::wstring& ini, const std::wstring& section, const std::wstring& key, const std::wstring& value) {
        WritePrivateProfileStringW(section.c_str(), key.c_str(), value.c_str(), ini.c_str());
    }

    void WriteInt(const std::wstring& ini, const std::wstring& section, const std::wstring& key, int value) {
        WriteText(ini, section, key, std::to_wstring(value));
    }

    std::wstring ReadText(const std::wstring& ini, const std::wstring& section, const std::wstring& key) {
        wchar_t text[128] = {};
        GetPrivateProfileStringW(section.c_str(), key.c_str(), L"", text, static_cast<DWORD>(std::size(text)), ini.c_str());
        return text;
    }

    float ReadFloat(const std::wstring& ini, const std::wstring& section, const std::wstring& key, float def, float lo, float hi) {
        const std::wstring text  = ReadText(ini, section, key);
        wchar_t*           end   = nullptr;
        const float        value = std::wcstof(text.c_str(), &end);
        if (end == text.c_str() || !std::isfinite(value)) return def;
        return limits::Snap(value, lo, hi);
    }

    void WriteFloat(const std::wstring& ini, const std::wstring& section, const std::wstring& key, float value) {
        wchar_t text[32];
        std::swprintf(text, std::size(text), L"%.1f", static_cast<double>(value));
        WriteText(ini, section, key, text);
    }

    void DeleteKey(const std::wstring& ini, const wchar_t* section, const wchar_t* key) {
        WritePrivateProfileStringW(section, key, nullptr, ini.c_str());
    }

    void DeleteSection(const std::wstring& ini, const std::wstring& section) {
        WritePrivateProfileStringW(section.c_str(), nullptr, nullptr, ini.c_str());
    }

    std::wstring Widen(const std::string& text) {
        std::wstring wide;
        for (char c : text) wide += static_cast<wchar_t>(static_cast<unsigned char>(c));
        return wide;
    }

    std::string Narrow(const std::wstring& text) {
        std::string narrow;
        for (wchar_t c : text) narrow += c < 0x80 ? static_cast<char>(c) : '?';
        return narrow;
    }

    Settings ReadClicks(const std::wstring& ini, const Place& at, const Settings& d) {
        using namespace limits;
        const std::wstring& L  = at.left;
        const std::wstring& R  = at.right;
        const std::wstring& lp = at.leftPrefix;
        const std::wstring& rp = at.rightPrefix;
        const int leftMaskLimit  = items::MaskLimit(items::kLeftCategories);
        const int rightMaskLimit = items::MaskLimit(items::kRightCategories);

        Settings s            = d;
        s.leftEnabled         = ReadBool(ini, L, lp + L"Enabled", d.leftEnabled);
        s.leftMinCps          = ReadFloat(ini, L, lp + L"MinCps", d.leftMinCps, kMinCps, kMaxCps);
        s.leftMaxCps          = ReadFloat(ini, L, lp + L"MaxCps", d.leftMaxCps, kMinCps, kMaxCps);
        s.leftSpikes          = ReadBool(ini, L, lp + L"Spikes", d.leftSpikes);
        s.spikeHeight         = static_cast<SpikeHeight>(
            ReadInt(ini, L, lp + L"SpikeHeight", static_cast<int>(d.spikeHeight), 0, static_cast<int>(SpikeHeight::Target)));
        s.spikeMinBoost       = ReadFloat(ini, L, lp + L"SpikeMinBoost", d.spikeMinBoost, kMinBoost, kMaxBoost);
        s.spikeMaxBoost       = ReadFloat(ini, L, lp + L"SpikeMaxBoost", d.spikeMaxBoost, kMinBoost, kMaxBoost);
        s.spikeMinTarget      = ReadFloat(ini, L, lp + L"SpikeMinTarget", d.spikeMinTarget, kMinCps, kMaxCps);
        s.spikeMaxTarget      = ReadFloat(ini, L, lp + L"SpikeMaxTarget", d.spikeMaxTarget, kMinCps, kMaxCps);
        s.spikeMinDuration    = ReadFloat(ini, L, lp + L"SpikeMinDuration", d.spikeMinDuration, kMinDuration, kMaxDuration);
        s.spikeMaxDuration    = ReadFloat(ini, L, lp + L"SpikeMaxDuration", d.spikeMaxDuration, kMinDuration, kMaxDuration);
        s.spikeRamp           = ReadFloat(ini, L, lp + L"SpikeRamp", d.spikeRamp, kMinRamp, kMaxRamp);
        s.spikeMinEvery       = ReadFloat(ini, L, lp + L"SpikeMinEvery", d.spikeMinEvery, kMinEvery, kMaxEvery);
        s.spikeMaxEvery       = ReadFloat(ini, L, lp + L"SpikeMaxEvery", d.spikeMaxEvery, kMinEvery, kMaxEvery);
        s.spikeCooldown       = ReadFloat(ini, L, lp + L"SpikeCooldown", d.spikeCooldown, kMinCooldown, kMaxCooldown);
        s.spikeRandom         = ReadBool(ini, L, lp + L"SpikeRandom", d.spikeRandom);
        s.spikesOnPlayers     = ReadBool(ini, L, lp + L"SpikesOnPlayers", d.spikesOnPlayers);
        s.spikeOpener         = ReadBool(ini, L, lp + L"SpikeOpener", d.spikeOpener);
        s.spikeHitSync        = ReadBool(ini, L, lp + L"SpikeHitSync", d.spikeHitSync);
        s.spikeCounter        = ReadBool(ini, L, lp + L"SpikeCounter", d.spikeCounter);
        s.spikeSyncOffset     = ReadFloat(ini, L, lp + L"SpikeSyncOffset", d.spikeSyncOffset, kMinSyncOffset, kMaxSyncOffset);
        s.jitter              = ReadBool(ini, L, lp + L"Jitter", d.jitter);
        s.jitterStrength      = ReadFloat(ini, L, lp + L"JitterStrength", d.jitterStrength, kMinJitter, kMaxJitter);
        s.inventory           = ReadBool(ini, L, lp + L"Inventory", d.inventory);
        s.inventoryMinCps     = ReadFloat(ini, L, lp + L"InventoryMinCps", d.inventoryMinCps, kMinCps, kMaxCps);
        s.inventoryMaxCps     = ReadFloat(ini, L, lp + L"InventoryMaxCps", d.inventoryMaxCps, kMinCps, kMaxCps);
        s.allowBreakingBlocks = ReadBool(ini, L, lp + L"AllowBreakingBlocks", d.allowBreakingBlocks);
        s.leftItemMask        = ReadMask(ini, L, lp + L"ItemMask", d.leftItemMask, leftMaskLimit);

        s.rightEnabled        = ReadBool(ini, R, rp + L"Enabled", d.rightEnabled);
        s.rightMinCps         = ReadFloat(ini, R, rp + L"MinCps", d.rightMinCps, kMinCps, kMaxCps);
        s.rightMaxCps         = ReadFloat(ini, R, rp + L"MaxCps", d.rightMaxCps, kMinCps, kMaxCps);
        s.rodMinCps           = ReadFloat(ini, R, rp + L"RodMinCps", d.rodMinCps, kMinCps, kMaxCps);
        s.rodMaxCps           = ReadFloat(ini, R, rp + L"RodMaxCps", d.rodMaxCps, kMinCps, kMaxCps);
        s.rightItemMask       = ReadMask(ini, R, rp + L"ItemMask", d.rightItemMask, rightMaskLimit);

        if (!ReadBool(ini, L, lp + L"ItemFilter", true)) s.leftItemMask  = 0;
        if (!ReadBool(ini, R, rp + L"ItemFilter", true)) s.rightItemMask = 0;

        SortRange(s.leftMinCps, s.leftMaxCps);
        SortRange(s.spikeMinBoost, s.spikeMaxBoost);
        SortRange(s.spikeMinTarget, s.spikeMaxTarget);
        SortRange(s.spikeMinDuration, s.spikeMaxDuration);
        SortRange(s.spikeMinEvery, s.spikeMaxEvery);
        SortRange(s.inventoryMinCps, s.inventoryMaxCps);
        SortRange(s.rightMinCps, s.rightMaxCps);
        SortRange(s.rodMinCps, s.rodMaxCps);
        return s;
    }

    void WriteClicks(const std::wstring& ini, const Place& at, const Settings& s) {
        const std::wstring& L  = at.left;
        const std::wstring& R  = at.right;
        const std::wstring& lp = at.leftPrefix;
        const std::wstring& rp = at.rightPrefix;

        WriteInt(ini, L, lp + L"Enabled", s.leftEnabled);
        WriteFloat(ini, L, lp + L"MinCps", s.leftMinCps);
        WriteFloat(ini, L, lp + L"MaxCps", s.leftMaxCps);
        WriteInt(ini, L, lp + L"Spikes", s.leftSpikes);
        WriteInt(ini, L, lp + L"SpikeHeight", static_cast<int>(s.spikeHeight));
        WriteFloat(ini, L, lp + L"SpikeMinBoost", s.spikeMinBoost);
        WriteFloat(ini, L, lp + L"SpikeMaxBoost", s.spikeMaxBoost);
        WriteFloat(ini, L, lp + L"SpikeMinTarget", s.spikeMinTarget);
        WriteFloat(ini, L, lp + L"SpikeMaxTarget", s.spikeMaxTarget);
        WriteFloat(ini, L, lp + L"SpikeMinDuration", s.spikeMinDuration);
        WriteFloat(ini, L, lp + L"SpikeMaxDuration", s.spikeMaxDuration);
        WriteFloat(ini, L, lp + L"SpikeRamp", s.spikeRamp);
        WriteFloat(ini, L, lp + L"SpikeMinEvery", s.spikeMinEvery);
        WriteFloat(ini, L, lp + L"SpikeMaxEvery", s.spikeMaxEvery);
        WriteFloat(ini, L, lp + L"SpikeCooldown", s.spikeCooldown);
        WriteInt(ini, L, lp + L"SpikeRandom", s.spikeRandom);
        WriteInt(ini, L, lp + L"SpikesOnPlayers", s.spikesOnPlayers);
        WriteInt(ini, L, lp + L"SpikeOpener", s.spikeOpener);
        WriteInt(ini, L, lp + L"SpikeHitSync", s.spikeHitSync);
        WriteInt(ini, L, lp + L"SpikeCounter", s.spikeCounter);
        WriteFloat(ini, L, lp + L"SpikeSyncOffset", s.spikeSyncOffset);
        WriteInt(ini, L, lp + L"Jitter", s.jitter);
        WriteFloat(ini, L, lp + L"JitterStrength", s.jitterStrength);
        WriteInt(ini, L, lp + L"Inventory", s.inventory);
        WriteFloat(ini, L, lp + L"InventoryMinCps", s.inventoryMinCps);
        WriteFloat(ini, L, lp + L"InventoryMaxCps", s.inventoryMaxCps);
        WriteInt(ini, L, lp + L"AllowBreakingBlocks", s.allowBreakingBlocks);
        WriteInt(ini, L, lp + L"ItemMask", s.leftItemMask);

        WriteInt(ini, R, rp + L"Enabled", s.rightEnabled);
        WriteFloat(ini, R, rp + L"MinCps", s.rightMinCps);
        WriteFloat(ini, R, rp + L"MaxCps", s.rightMaxCps);
        WriteFloat(ini, R, rp + L"RodMinCps", s.rodMinCps);
        WriteFloat(ini, R, rp + L"RodMaxCps", s.rodMaxCps);
        WriteInt(ini, R, rp + L"ItemMask", s.rightItemMask);
    }

    void LoadProfiles(const std::wstring& ini) {
        const Settings defaults;
        std::vector<profiles::Profile> list;
        for (int i = 0; i < profiles::kMaxProfiles; ++i) {
            const std::string name = profiles::CleanName(Narrow(ReadText(ini, ProfileSection(i), L"Name")));
            if (name.empty()) break;
            list.push_back({name, ReadClicks(ini, ProfilePlace(i), defaults)});
        }
        const int active = ReadInt(ini, L"Profiles", L"Active", 0, 0, static_cast<int>(list.size())) - 1;
        profiles::Replace(std::move(list), active);
    }

    Language SystemLanguage() {
        return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH ? Language::French : Language::English;
    }

    Language ReadLanguage(const std::wstring& ini) {
        const std::wstring code = ReadText(ini, L"Interface", L"Language");
        if (code == L"fr") return Language::French;
        if (code == L"en") return Language::English;
        return SystemLanguage();
    }

    void SaveProfiles(const std::wstring& ini) {
        int active = profiles::kNone;
        const std::vector<profiles::Profile> list = profiles::Snapshot(active);

        WriteInt(ini, L"Profiles", L"Key", state::profileKey);
        WriteInt(ini, L"Profiles", L"Active", active + 1);
        for (int i = 0; i < profiles::kMaxProfiles; ++i) DeleteSection(ini, ProfileSection(i));
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            WriteText(ini, ProfileSection(i), L"Name", Widen(list[i].name));
            WriteClicks(ini, ProfilePlace(i), list[i].settings);
        }
    }
}

namespace config {
    void Load() {
        const std::wstring ini = IniPath();
        const Settings d;

        state::leftKey    = ReadInt(ini, L"Left", L"Key", 0, 0, 0xFE);
        state::rightKey   = ReadInt(ini, L"Right", L"Key", 0, 0, 0xFE);
        state::profileKey = ReadInt(ini, L"Profiles", L"Key", 0, 0, 0xFE);
        state::language   = ReadLanguage(ini);

        state::SetSettings(ReadClicks(ini, kBasePlace, d));

        LoadProfiles(ini);
    }

    void Save() {
        const std::wstring ini = IniPath();
        const Settings s = state::GetSettings();

        DeleteSection(ini, L"General");
        DeleteKey(ini, L"Left", L"NoHitDelay");
        DeleteKey(ini, L"Right", L"Slots");
        DeleteKey(ini, L"Right", L"SlotMask");
        DeleteKey(ini, L"Left", L"ItemFilter");
        DeleteKey(ini, L"Right", L"ItemFilter");
        DeleteKey(ini, L"Right", L"Spikes");
        DeleteKey(ini, L"Right", L"SpikeStrength");
        DeleteKey(ini, L"Left", L"Humanize");
        DeleteKey(ini, L"Left", L"SpikeStrength");
        DeleteKey(ini, L"Right", L"Humanize");
        DeleteKey(ini, L"Left", L"SpikeRate");

        WriteInt(ini, L"Left", L"Key", state::leftKey);
        WriteInt(ini, L"Right", L"Key", state::rightKey);
        WriteText(ini, L"Interface", L"Language", state::language == Language::French ? L"fr" : L"en");
        WriteClicks(ini, kBasePlace, s);

        SaveProfiles(ini);
    }
}
