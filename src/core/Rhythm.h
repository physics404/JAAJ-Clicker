#pragma once
#include <random>

struct RhythmParams {
    double minCps   = 10.0;
    double maxCps   = 14.0;
    double humanize = 0.25;
    double spikes   = 0.0;

    bool operator==(const RhythmParams&) const = default;
};

class Rhythm {
public:
    double NextInterval(const RhythmParams& p, std::mt19937& rng);
    double HoldRatio(const RhythmParams& p, std::mt19937& rng) const;

private:
    void Restart(const RhythmParams& p, std::mt19937& rng);
    void PickTarget(const RhythmParams& p, std::mt19937& rng);
    void MaybeStartSpike(const RhythmParams& p, double intervalMs, std::mt19937& rng);

    RhythmParams last_;
    bool         started_         = false;
    double       rate_            = 0.0;
    double       target_          = 0.0;
    double       untilRetargetMs_ = 0.0;
    int          spikeClicksLeft_ = 0;
    double       spikeBoost_      = 0.0;
};
