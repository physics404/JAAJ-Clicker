#include "core/Clicker.h"

#include <algorithm>
#include <deque>

#include "core/Items.h"
#include "core/Jitter.h"
#include "core/Target.h"
#include "core/Timer.h"

namespace {
    constexpr double kIdlePollMs    = 2.0;
    constexpr double kSliceMs       = 5.0;
    constexpr double kResumeGraceMs = 250.0;
    constexpr double kCpsWindowMs   = 1000.0;
}

void Clicker::Start() {
    thread_ = std::thread(&Clicker::Run, this);
}

void Clicker::Join() {
    if (thread_.joinable()) thread_.join();
}

bool Clicker::IsHeld() const {
    const bool left = button_ == MouseButton::Left;
    if (!(left ? state::leftHeld : state::rightHeld)) return false;

    if (GetSystemMetrics(SM_SWAPBUTTON)) return true;
    return (GetAsyncKeyState(left ? VK_LBUTTON : VK_RBUTTON) & 0x8000) != 0;
}

bool Clicker::ShouldClick(const Settings& s, const GameView& view) const {
    if (!IsHeld()) return false;

    if (button_ == MouseButton::Left)
        return s.leftEnabled && (view.inGame || (s.inventory && view.inContainer));

    if (!s.rightEnabled || !view.inGame) return false;
    if (!s.itemFilter) return true;
    const auto category = items::Categorize(view.heldItemId);
    return category && ((s.itemMask >> static_cast<int>(*category)) & 1);
}

bool Clicker::HoldsForBlock(const Settings& s, const GameView& view) const {
    return button_ == MouseButton::Left && s.allowBreakingBlocks && view.lookingAtBlock;
}

double Clicker::NextInterval(const Settings& s, std::mt19937& rng) const {
    const bool left = button_ == MouseButton::Left;
    double lo = left ? s.leftMinCps : s.rightMinCps;
    double hi = left ? s.leftMaxCps : s.rightMaxCps;
    if (hi < lo) std::swap(lo, hi);
    const double cps = std::uniform_real_distribution<double>(lo, hi)(rng);
    return 1000.0 / std::max(cps, 1.0);
}

void Clicker::Post(HWND hwnd, bool down) const {
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd, &pt);
    const LPARAM pos = MAKELPARAM(pt.x, pt.y);

    if (button_ == MouseButton::Left)
        PostMessageW(hwnd, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, pos);
    else
        PostMessageW(hwnd, down ? WM_RBUTTONDOWN : WM_RBUTTONUP, down ? MK_RBUTTON : 0, pos);
}

void Clicker::PublishMeasuredCps(std::deque<double>& clicks) const {
    const double now = NowMs();
    while (!clicks.empty() && now - clicks.front() > kCpsWindowMs) clicks.pop_front();

    float cps = 0.0f;
    if (clicks.size() >= 2 && clicks.back() > clicks.front())
        cps = static_cast<float>((clicks.size() - 1) * 1000.0 / (clicks.back() - clicks.front()));
    (button_ == MouseButton::Left ? state::leftMeasuredCps : state::rightMeasuredCps) = cps;
}

void Clicker::Run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    PreciseTimer timer;
    std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<double> holdRatio(0.30, 0.55);
    Jitter             jitter;
    std::deque<double> recentClicks;
    bool               clicking  = false;
    bool               holding   = false;
    double             next      = 0.0;
    double             stoppedAt = -1e9;

    while (state::running) {
        PublishMeasuredCps(recentClicks);
        const Settings s    = state::GetSettings();
        HWND           hwnd = GetMinecraftWindow();
        const GameView view = hwnd ? ObserveGame(hwnd) : GameView{};

        if (!hwnd || !ShouldClick(s, view)) {
            holding = false;
            if (clicking) {
                clicking  = false;
                stoppedAt = NowMs();
                if (hwnd) jitter.Reset();
            }
            timer.SleepMs(kIdlePollMs);
            continue;
        }

        if (HoldsForBlock(s, view)) {
            if (clicking) {
                clicking = false;
                jitter.Reset();
            }
            if (!holding) {
                Post(hwnd, true);
                holding = true;
            }
            stoppedAt = NowMs();
            timer.SleepMs(kIdlePollMs);
            continue;
        }
        holding = false;

        if (!clicking) {
            clicking = true;
            const double now = NowMs();
            next = now - stoppedAt < kResumeGraceMs ? std::max(next, now) : now + NextInterval(s, rng);
            continue;
        }

        const double now = NowMs();
        if (now < next) {
            timer.SleepUntil(std::min(next, now + kSliceMs));
            continue;
        }

        if (button_ == MouseButton::Left && s.jitter && view.inGame)
            jitter.Step(s.jitterStrength, rng);

        const double interval = NextInterval(s, rng);
        Post(hwnd, true);
        recentClicks.push_back(NowMs());
        timer.SleepUntil(next + interval * holdRatio(rng));
        Post(hwnd, false);

        next += interval;
        if (next < NowMs()) next = NowMs();
    }
}
