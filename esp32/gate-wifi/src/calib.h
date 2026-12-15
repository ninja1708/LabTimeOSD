// Gate sensitivity: live levels from ESP RSSI, its detector settings per channel,
// and the measurements the phone page uses to propose a threshold.
// No Arduino in here, like battery.h. All levels are tenths of a dB; the
// thresholds are fixed signal levels (noise about -2 dB, overload about 54 dB).
//
// From ESP RSSI (the last number is the sum of the others, so noise is dropped):
//   "#V above level  above level  ... sum"  10 times a second, R1 R3 R6 R7:
//       the highest reading over the floor, and the highest absolute one
//   "#S channel enter exit minlap sum"      its settings, every channel in turn
// To ESP RSSI, when those differ from what was saved here:
//   "SET channel enter exit minlap sum"
// So a restarted ESP RSSI gets its settings back within a few seconds.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace calib {

constexpr int kCh = 4;
constexpr int kEnterMin = 20, kEnterMax = 600, kMinLapMin = 10, kMinLapMax = 1200;
constexpr int kNone = -10000;          // not measured
constexpr uint32_t kMeasureMs = 20000;
constexpr uint32_t kTailMs = 3000;     // a pass is reported after it ends

struct Settings {
    int enter = 300, exit = 250, minLap = 50;
    bool operator==(const Settings& o) const { return enter == o.enter && exit == o.exit && minLap == o.minLap; }
};

// The pass ends 5 dB under its start: a low end would keep a quad that stays
// nearby "in the gate" for too long, and such passes are rejected.
inline Settings make(int enter, int minLap) {
    Settings s;
    s.enter = enter;
    s.exit = enter - 50 < 10 ? 10 : enter - 50;
    s.minLap = minLap;
    return s;
}
inline bool valid(const Settings& s) {
    return s.enter >= kEnterMin && s.enter <= kEnterMax && s.exit >= 10 && s.exit < s.enter && s.minLap >= kMinLapMin &&
           s.minLap <= kMinLapMax;
}

struct Peak {
    int above = kNone, level = kNone;
    void feed(int a, int l) {
        if (a > above) above = a;
        if (l > level) level = l;
    }
};

class Calib {
public:
    Settings saved[kCh], gate[kCh];            // wanted, and what ESP RSSI reports
    bool isSaved[kCh] = {}, known[kCh] = {};   // without a saved one ESP RSSI keeps its own
    Peak now[kCh], near_[kCh], in_[kCh];

    // One "#..." line. False if it is damaged or unknown.
    // *resend: the channel whose settings have to go to ESP RSSI, or -1.
    bool feed(const char* line, uint32_t ms, int* resend) {
        *resend = -1;
        int v[9], e = 0;
        if (sscanf(line, "#V %d %d %d %d %d %d %d %d %d%n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &e) == 9 && !line[e]) {
            if (v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7] != v[8]) return false;
            heard_ = true;
            at_ = ms;
            for (int ch = 0; ch < kCh; ++ch) {
                now[ch].above = v[2 * ch];
                now[ch].level = v[2 * ch + 1];
            }
            if (left(ms)) (isIn_ ? in_ : near_)[ch_].feed(now[ch_].above, now[ch_].level);
            return true;
        }
        if (sscanf(line, "#S %d %d %d %d %d%n", &v[0], &v[1], &v[2], &v[3], &v[4], &e) == 5 && !line[e]) {
            if (v[0] + v[1] + v[2] + v[3] != v[4] || v[0] < 0 || v[0] >= kCh) return false;
            Settings& g = gate[v[0]];
            g.enter = v[1], g.exit = v[2], g.minLap = v[3];
            known[v[0]] = true;
            if (isSaved[v[0]] && !(g == saved[v[0]])) *resend = v[0];
            return true;
        }
        return false;
    }
    bool live(uint32_t ms) const { return heard_ && ms - at_ < 1500; }
    void command(int ch, char* out, size_t cap) const {
        const Settings& s = saved[ch];
        snprintf(out, cap, "SET %d %d %d %d %d\n", ch, s.enter, s.exit, s.minLap, ch + s.enter + s.exit + s.minLap);
    }

    // A measurement: the highest reading of one channel in the next 20 s.
    void measure(int ch, bool in, uint32_t ms) {
        ch_ = ch, isIn_ = in, from_ = ms, running_ = true;
        (in ? in_ : near_)[ch] = Peak();
    }
    uint32_t left(uint32_t ms) const { return running_ && ms - from_ < kMeasureMs ? kMeasureMs - (ms - from_) : 0; }
    bool measuringIn() const { return isIn_; }
    int channel() const { return ch_; }
    // Passes made for a measurement are not laps.
    bool ignoresLaps(int ch, uint32_t ms) const { return running_ && ch == ch_ && ms - from_ < kMeasureMs + kTailMs; }
    // Call often: ends the measurement, so that a wrapped clock starts no old one.
    void tick(uint32_t ms) {
        if (running_ && ms - from_ >= kMeasureMs + kTailMs) running_ = false;
    }

private:
    bool heard_ = false, running_ = false, isIn_ = false;
    uint32_t at_ = 0, from_ = 0;
    int ch_ = 0;
};

}  // namespace calib
