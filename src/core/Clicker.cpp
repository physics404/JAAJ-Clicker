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

    double Fraction(float percent) {
        return std::clamp(static_cast<double>(percent) / 100.0, 0.0, 1.0);
    }

    RhythmParams Steady(float minCps, float maxCps, float humanize) {
        return {std::min(minCps, maxCps), std::max(minCps, maxCps), Fraction(humanize), 0.0};
    }
}

void Clicker::Start() {
    thread_ = std::thread(&Clicker::Run, this);
}

void Clicker::Join() {
    if (thread_.joinable()) thread_.join();
}

bool Clicker::IsHeld() const {
    if (!(IsLeft() ? state::leftHeld : state::rightHeld)) return false;

    if (GetSystemMetrics(SM_SWAPBUTTON)) return true;
    return (GetAsyncKeyState(IsLeft() ? VK_LBUTTON : VK_RBUTTON) & 0x8000) != 0;
}

bool Clicker::IsTesting() const {
    return state::testing == (IsLeft() ? TestTarget::Left : TestTarget::Right) && IsHeld();
}

bool Clicker::ShouldClick(const Settings& s, const GameView& view) const {
    if (!IsHeld()) return false;

    if (IsLeft()) {
        if (!s.leftEnabled) return false;
        if (!view.inGame) return s.inventory && view.inContainer;
        return s.leftItemMask == 0 || items::Allows(items::kLeftCategories, s.leftItemMask, view.heldItemId);
    }

    if (!s.rightEnabled || !view.inGame || items::IsSingleUse(view.heldItemId)) return false;
    return s.rightItemMask == 0 || items::Allows(items::kRightCategories, s.rightItemMask, view.heldItemId);
}

bool Clicker::HoldsForBlock(const Settings& s, const GameView& view) const {
    return IsLeft() && s.allowBreakingBlocks && view.lookingAtBlock;
}

RhythmParams Clicker::ColumnRhythm(const Settings& s) const {
    if (IsLeft()) {
        RhythmParams p = Steady(s.leftMinCps, s.leftMaxCps, s.leftHumanize);
        if (s.leftSpikes) p.spikes = Fraction(s.leftSpikeStrength);
        return p;
    }
    return Steady(s.rightMinCps, s.rightMaxCps, s.rightHumanize);
}

std::optional<RhythmParams> Clicker::PlanClicks(const Settings& s, const GameView& view, bool testing) const {
    if (testing) return ColumnRhythm(s);
    if (!ShouldClick(s, view)) return std::nullopt;

    if (IsLeft() && !view.inGame) return Steady(s.inventoryMinCps, s.inventoryMaxCps, s.leftHumanize);
    if (!IsLeft() && items::IsFishingRod(view.heldItemId)) return Steady(s.rodMinCps, s.rodMaxCps, s.rightHumanize);
    return ColumnRhythm(s);
}

void Clicker::Post(HWND hwnd, bool down) const {
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd, &pt);
    const LPARAM pos = MAKELPARAM(pt.x, pt.y);

    if (IsLeft())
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
    (IsLeft() ? state::leftMeasuredCps : state::rightMeasuredCps) = cps;
}

void Clicker::Run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    PreciseTimer       timer;
    std::mt19937       rng{std::random_device{}()};
    Rhythm             rhythm;
    Jitter             jitter;
    std::deque<double> recentClicks;
    bool               clicking  = false;
    bool               holding   = false;
    double             next      = 0.0;
    double             stoppedAt = -1e9;

    while (state::running) {
        PublishMeasuredCps(recentClicks);
        const Settings s       = state::GetSettings();
        const bool     testing = IsTesting();
        HWND           hwnd    = testing ? nullptr : GetMinecraftWindow();
        const GameView view    = hwnd ? ObserveGame(hwnd) : GameView{};
        const std::optional<RhythmParams> plan = (testing || hwnd) ? PlanClicks(s, view, testing) : std::nullopt;

        if (!plan) {
            holding = false;
            if (clicking) {
                clicking  = false;
                stoppedAt = NowMs();
                jitter.Reset();
            }
            timer.SleepMs(kIdlePollMs);
            continue;
        }

        if (!testing && HoldsForBlock(s, view)) {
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
            next = now - stoppedAt < kResumeGraceMs ? std::max(next, now) : now + rhythm.NextInterval(*plan, rng);
            continue;
        }

        const double now = NowMs();
        if (now < next) {
            timer.SleepUntil(std::min(next, now + kSliceMs));
            continue;
        }

        if (!testing && IsLeft() && s.jitter && view.inGame)
            jitter.Step(s.jitterStrength, rng);

        const double interval = rhythm.NextInterval(*plan, rng);
        const double hold     = interval * rhythm.HoldRatio(*plan, rng);
        if (!testing) Post(hwnd, true);
        const double pressedAt = NowMs();
        recentClicks.push_back(pressedAt);
        state::RecordClick(IsLeft(), pressedAt);
        timer.SleepUntil(next + hold);
        if (!testing) Post(hwnd, false);

        next += interval;
        if (next < NowMs()) next = NowMs();
    }
}
