#include "core/Rhythm.h"

#include <algorithm>
#include <cmath>

#include "core/State.h"

namespace {
    constexpr double kSteadyDriftMs     = 3000.0;
    constexpr double kLooseDriftMs      = 400.0;
    constexpr double kSteadyRetargetMs  = 4000.0;
    constexpr double kLooseRetargetMs   = 700.0;
    constexpr double kMaxNoise          = 0.10;
    constexpr double kNoiseClip         = 2.5;
    constexpr double kHoldRatio         = 0.42;
    constexpr double kSteadyHoldSpread  = 0.03;
    constexpr double kLooseHoldSpread   = 0.08;
    constexpr double kMinHoldRatio      = 0.25;
    constexpr double kMaxHoldRatio      = 0.60;
    constexpr double kRareSpikesPerSec  = 0.15;
    constexpr double kOftenSpikesPerSec = 0.9;

    double Lerp(double a, double b, double t) {
        return a + (b - a) * t;
    }

    double Uniform(double lo, double hi, std::mt19937& rng) {
        return std::uniform_real_distribution<double>(lo, std::max(lo, hi))(rng);
    }
}

void Rhythm::Restart(const RhythmParams& p, std::mt19937& rng) {
    rate_            = Uniform(p.minCps, p.maxCps, rng);
    spikeClicksLeft_ = 0;
    started_         = true;
    PickTarget(p, rng);
}

void Rhythm::PickTarget(const RhythmParams& p, std::mt19937& rng) {
    target_          = Uniform(p.minCps, p.maxCps, rng);
    untilRetargetMs_ = Lerp(kSteadyRetargetMs, kLooseRetargetMs, p.humanize) * Uniform(0.5, 1.5, rng);
}

void Rhythm::MaybeStartSpike(const RhythmParams& p, double intervalMs, std::mt19937& rng) {
    if (p.spikes <= 0.0) return;
    const double perSecond = Lerp(kRareSpikesPerSec, kOftenSpikesPerSec, p.spikes);
    if (Uniform(0.0, 1.0, rng) >= perSecond * intervalMs / 1000.0) return;

    const int shortest = 2 + static_cast<int>(std::lround(2.0 * p.spikes));
    const int longest  = 4 + static_cast<int>(std::lround(4.0 * p.spikes));
    spikeClicksLeft_   = std::uniform_int_distribution<int>(shortest, longest)(rng);
    spikeBoost_        = Uniform(Lerp(0.12, 0.25, p.spikes), Lerp(0.20, 0.45, p.spikes), rng);
}

double Rhythm::NextInterval(const RhythmParams& p, std::mt19937& rng) {
    if (!started_ || p.minCps != last_.minCps || p.maxCps != last_.maxCps) Restart(p, rng);
    last_ = p;

    const double previousMs = 1000.0 / std::max(rate_, 1.0);
    const double driftMs    = Lerp(kSteadyDriftMs, kLooseDriftMs, p.humanize);
    rate_ += (target_ - rate_) * (1.0 - std::exp(-previousMs / driftMs));
    untilRetargetMs_ -= previousMs;
    if (untilRetargetMs_ <= 0.0) PickTarget(p, rng);

    double cps = rate_;
    if (spikeClicksLeft_ > 0) {
        cps *= 1.0 + spikeBoost_;
        --spikeClicksLeft_;
    } else {
        MaybeStartSpike(p, previousMs, rng);
    }

    const double spread = kMaxNoise * p.humanize;
    double       noise  = 0.0;
    if (spread > 0.0)
        noise = std::clamp(std::normal_distribution<double>(0.0, spread)(rng), -kNoiseClip * spread, kNoiseClip * spread);

    const double interval = 1000.0 / std::max(cps, 1.0) * (1.0 + noise);
    return std::clamp(interval, 1000.0 / limits::kMaxCps, 1000.0 / std::max(p.minCps, 1.0));
}

double Rhythm::HoldRatio(const RhythmParams& p, std::mt19937& rng) const {
    const double spread = Lerp(kSteadyHoldSpread, kLooseHoldSpread, p.humanize);
    return std::clamp(std::normal_distribution<double>(kHoldRatio, spread)(rng), kMinHoldRatio, kMaxHoldRatio);
}
