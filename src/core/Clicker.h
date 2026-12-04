#pragma once
#include <windows.h>

#include <deque>
#include <optional>
#include <random>
#include <thread>

#include "core/Rhythm.h"
#include "core/State.h"
#include "core/Target.h"

enum class MouseButton { Left, Right };

class Clicker {
public:
    explicit Clicker(MouseButton button) : button_(button) {}
    ~Clicker() { Join(); }

    void Start();
    void Join();

private:
    void   Run();
    bool   IsLeft() const { return button_ == MouseButton::Left; }
    bool   IsHeld() const;
    bool   IsTesting() const;
    bool   ShouldClick(const Settings& s, const GameView& view) const;
    bool   HoldsForBlock(const Settings& s, const GameView& view) const;
    RhythmParams                ColumnRhythm(const Settings& s) const;
    std::optional<RhythmParams> PlanClicks(const Settings& s, const GameView& view, bool testing) const;
    void   Post(HWND hwnd, bool down) const;
    void   PublishMeasuredCps(std::deque<double>& clicks) const;

    MouseButton button_;
    std::thread thread_;
};
