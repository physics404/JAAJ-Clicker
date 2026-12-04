#include "core/State.h"

#include <deque>
#include <mutex>

namespace {
    constexpr size_t kTraceSize = 240;

    std::mutex g_mutex;
    Settings   g_settings;

    std::mutex         g_traceMutex;
    std::deque<double> g_leftTrace;
    std::deque<double> g_rightTrace;
}

namespace state {
    std::atomic<bool>       running{true};
    std::atomic<int>        leftKey{0};
    std::atomic<int>        rightKey{0};
    std::atomic<int>        profileKey{0};
    std::atomic<BindTarget> binding{BindTarget::None};
    std::atomic<TestTarget> testing{TestTarget::None};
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

    void RecordClick(bool left, double timeMs) {
        std::lock_guard     lock(g_traceMutex);
        std::deque<double>& trace = left ? g_leftTrace : g_rightTrace;
        trace.push_back(timeMs);
        while (trace.size() > kTraceSize) trace.pop_front();
    }

    std::vector<double> RecentClicks(bool left) {
        std::lock_guard           lock(g_traceMutex);
        const std::deque<double>& trace = left ? g_leftTrace : g_rightTrace;
        return {trace.begin(), trace.end()};
    }
}
