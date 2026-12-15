#include "laps.h"

#include <math.h>
#include <stdlib.h>

namespace laps {

namespace {
constexpr float kFallS = 0.5f;          // floor's time constant on the way down
constexpr float kRiseDbPerS = 0.5f;     // floor's fastest climb
constexpr float kParkResetS = 8;        // in a pass this long: a parked quad, start again
int16_t centi(float db) { return (int16_t)(db > 327 ? 32700 : db < -327 ? -32700 : lroundf(db * 100)); }
}  // namespace

void PassDetector::configure(float enterDb, float exitDb, float minLapS) {
    if (!st_) {
        st_ = (uint16_t*)malloc(sizeof(uint16_t) * kMaxSamples);
        sv_ = (int16_t*)malloc(sizeof(int16_t) * kMaxSamples);
    }
    enter_ = enterDb;
    exit_ = exitDb < enterDb - 0.5f ? exitDb : enterDb - 0.5f;
    minLap_ = minLapS;
}

void PassDetector::reset() {
    init_ = inPass_ = haveLap_ = false;
}

bool PassDetector::push(double t, float db, Pass* out) {
    if (!isfinite(db)) return false;
    if (!init_) {
        init_ = true;
        v_ = floor_ = db;
        lastT_ = t;
        return false;
    }
    double dt = t - lastT_;
    if (dt < 0) dt = 0;
    if (dt > 0.5) dt = 0.5;
    lastT_ = t;
    v_ += (float)(1 - exp(-dt / smoothS_)) * (db - v_);

    if (!inPass_) {
        if (v_ < floor_) floor_ += (v_ - floor_) * fminf(1.0f, (float)dt / kFallS);
        else floor_ += fminf(v_ - floor_, kRiseDbPerS * (float)dt);
        if (v_ - floor_ >= enter_) {
            inPass_ = true;
            start_ = t;
            peak_ = v_;
            ns_ = 0;
            if (st_ && sv_) st_[0] = 0, sv_[0] = centi(v_), ns_ = 1;
        }
        return false;
    }

    if (st_ && sv_ && ns_ < kMaxSamples) {
        uint16_t ms = (uint16_t)((t - start_) * 1000 + 0.5);
        if (ms > st_[ns_ - 1]) st_[ns_] = ms, sv_[ns_] = centi(v_), ++ns_;   // one per ms
    }
    if (v_ > peak_) peak_ = v_;
    if (t - start_ > kParkResetS) {
        inPass_ = false;
        floor_ = v_;
        return false;
    }
    if (v_ - floor_ > exit_) return false;

    inPass_ = false;
    // The middle of the stretch within plateauDb of the peak.
    int top = centi(peak_ - plateauDb_);
    float a = -1, b = 0;   // seconds since start_
    for (int i = 0; i < ns_; ++i)
        if (sv_[i] >= top) {
            if (a < 0) a = st_[i] / 1000.0f;
            b = st_[i] / 1000.0f;
        }
    if (a < 0) a = b = 0;
    Pass p;
    p.t = start_ + (a + b) / 2 - smoothS_;
    p.peakDb = peak_ - floor_;
    p.durationS = (float)(t - start_);
    p.rejected = 0;
    p.channel = 0;
    if (p.durationS > maxPassS_) p.rejected = kTooLong;
    else if (haveLap_ && p.t - lastLapT_ < minLap_) p.rejected = kTooSoon;
    else haveLap_ = true, lastLapT_ = p.t;
    *out = p;
    return true;
}

void Session::clear() {
    started_ = false;
    total_ = 0;
    best_ = -1;
}

float Session::pass(double t) {
    if (!started_) {
        started_ = true;
        lastT_ = t;
        return -1;
    }
    float s = (float)(t - lastT_);
    lastT_ = t;
    times_[total_ % kKeep] = s;
    ++total_;
    if (best_ < 0 || s < best_) best_ = s;
    return s;
}

void Session::exportTo(Stored& s) const {
    s.total = total_;
    s.best = best_;
    for (int i = 0; i < kKeep; ++i) s.times[i] = times_[i];
}

void Session::importFrom(const Stored& s) {
    clear();
    if (s.total < 0) return;
    total_ = s.total;
    best_ = s.best;
    for (int i = 0; i < kKeep; ++i) times_[i] = s.times[i];
}

float Session::lap(int k) const {
    if (k < 0 || k >= total_ || k >= kKeep) return -1;
    return times_[(total_ - 1 - k) % kKeep];
}

}  // namespace laps
