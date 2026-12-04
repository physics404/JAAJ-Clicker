#pragma once
#include <windows.h>

#include <deque>
#include <random>
#include <thread>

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
    bool   IsHeld() const;
    bool   ShouldClick(const Settings& s, const GameView& view) const;
    bool   HoldsForBlock(const Settings& s, const GameView& view) const;
    double NextInterval(const Settings& s, std::mt19937& rng) const;
    void   Post(HWND hwnd, bool down) const;
    void   PublishMeasuredCps(std::deque<double>& clicks) const;

    MouseButton button_;
    std::thread thread_;
};
