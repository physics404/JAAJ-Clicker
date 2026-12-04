#include "core/State.h"

#include <mutex>

namespace {
    std::mutex g_mutex;
    Settings   g_settings;
}

namespace state {
    std::atomic<bool>       running{true};
    std::atomic<int>        leftKey{0};
    std::atomic<int>        rightKey{0};
    std::atomic<BindTarget> binding{BindTarget::None};
    std::atomic<bool>       leftHeld{false};
    std::atomic<bool>       rightHeld{false};
    std::atomic<float>      leftMeasuredCps{0.0f};
    std::atomic<float>      rightMeasuredCps{0.0f};

    Settings GetSettings() {
        std::lock_guard lock(g_mutex);
        return g_settings;
    }

    void SetSettings(const Settings& s) {
        std::lock_guard lock(g_mutex);
        g_settings = s;
    }

    void UpdateSettings(const std::function<void(Settings&)>& fn) {
        std::lock_guard lock(g_mutex);
        fn(g_settings);
    }
}
