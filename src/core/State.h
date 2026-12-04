#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

struct Settings {
    bool     leftEnabled         = true;
    float    leftMinCps          = 10.0f;
    float    leftMaxCps          = 14.0f;
    float    leftHumanize        = 25.0f;
    bool     leftSpikes          = false;
    float    leftSpikeStrength   = 40.0f;
    bool     jitter              = false;
    float    jitterStrength      = 2.0f;
    bool     inventory           = false;
    float    inventoryMinCps     = 8.0f;
    float    inventoryMaxCps     = 10.0f;
    bool     allowBreakingBlocks = false;
    uint8_t  leftItemMask        = 0;

    bool     rightEnabled        = false;
    float    rightMinCps         = 14.0f;
    float    rightMaxCps         = 18.0f;
    float    rightHumanize       = 25.0f;
    float    rodMinCps           = 3.0f;
    float    rodMaxCps           = 4.0f;
    uint8_t  rightItemMask       = 0;

    bool operator==(const Settings&) const = default;
};

namespace limits {
    constexpr float kMinCps     = 1.0f;
    constexpr float kMaxCps     = 30.0f;
    constexpr float kMinJitter  = 1.0f;
    constexpr float kMaxJitter  = 10.0f;
    constexpr float kMinPercent = 0.0f;
    constexpr float kMaxPercent = 100.0f;
    constexpr float kValueStep  = 0.1f;

    inline float Snap(float value, float lo, float hi) {
        return std::clamp(std::round(value / kValueStep) * kValueStep, lo, hi);
    }
}

enum class BindTarget : int { None, Left, Right, Profile };
enum class TestTarget : int { None, Left, Right };

namespace state {
    Settings GetSettings();
    void     SetSettings(const Settings& s);
    void     UpdateSettings(const std::function<void(Settings&)>& fn);

    void                RecordClick(bool left, double timeMs);
    std::vector<double> RecentClicks(bool left);

    extern std::atomic<bool>       running;
    extern std::atomic<int>        leftKey;
    extern std::atomic<int>        rightKey;
    extern std::atomic<int>        profileKey;
    extern std::atomic<BindTarget> binding;
    extern std::atomic<TestTarget> testing;
    extern std::atomic<bool>       leftHeld;
    extern std::atomic<bool>       rightHeld;
    extern std::atomic<float>      leftMeasuredCps;
    extern std::atomic<float>      rightMeasuredCps;
}
