#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>

struct Settings {
    bool     noHitDelay          = true;

    bool     leftEnabled         = true;
    float    leftMinCps          = 10.0f;
    float    leftMaxCps          = 14.0f;
    bool     jitter              = false;
    float    jitterStrength      = 2.0f;
    bool     inventory           = false;
    bool     allowBreakingBlocks = false;

    bool     rightEnabled        = false;
    float    rightMinCps         = 14.0f;
    float    rightMaxCps         = 18.0f;
    bool     itemFilter          = false;
    uint8_t  itemMask            = 0;

    bool operator==(const Settings&) const = default;
};

namespace limits {
    constexpr float kMinCps    = 1.0f;
    constexpr float kMaxCps    = 30.0f;
    constexpr float kMinJitter = 1.0f;
    constexpr float kMaxJitter = 10.0f;
    constexpr float kValueStep = 0.1f;

    inline float Snap(float value, float lo, float hi) {
        return std::clamp(std::round(value / kValueStep) * kValueStep, lo, hi);
    }
}

enum class BindTarget : int { None, Left, Right };

namespace state {
    Settings GetSettings();
    void     SetSettings(const Settings& s);
    void     UpdateSettings(const std::function<void(Settings&)>& fn);

    extern std::atomic<bool>       running;
    extern std::atomic<int>        leftKey;
    extern std::atomic<int>        rightKey;
    extern std::atomic<BindTarget> binding;
    extern std::atomic<bool>       leftHeld;
    extern std::atomic<bool>       rightHeld;
    extern std::atomic<float>      leftMeasuredCps;
    extern std::atomic<float>      rightMeasuredCps;
}
