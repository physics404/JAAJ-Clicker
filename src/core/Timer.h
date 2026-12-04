#pragma once
#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

inline double NowMs() {
    static const double ticksPerMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / ticksPerMs;
}

class PreciseTimer {
public:
    PreciseTimer() {
        handle_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (!handle_)
            handle_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
    ~PreciseTimer() {
        if (handle_) CloseHandle(handle_);
    }
    PreciseTimer(const PreciseTimer&)            = delete;
    PreciseTimer& operator=(const PreciseTimer&) = delete;

    void SleepMs(double ms) const {
        if (ms <= 0.0) return;
        if (!handle_) { Sleep(static_cast<DWORD>(ms)); return; }

        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(ms * 10000.0);
        if (due.QuadPart == 0) due.QuadPart = -1;
        SetWaitableTimer(handle_, &due, 0, nullptr, nullptr, FALSE);
        WaitForSingleObject(handle_, INFINITE);
    }

    void SleepUntil(double deadlineMs) const {
        SleepMs(deadlineMs - NowMs());
    }

private:
    HANDLE handle_ = nullptr;
};
