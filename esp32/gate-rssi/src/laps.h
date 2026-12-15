// Gate-pass detection and lap counting on the board: practice mode, one
// pilot per detector.
// No ESP-IDF in here.
#pragma once
#include <stdint.h>

namespace laps {

struct Pass {
    double t;          // seconds, the middle of the pass's plateau
    float peakDb;      // over the floor
    float durationS;
    int rejected;      // 0, kTooSoon or kTooLong
    int channel;       // which channel's detector (set by the scanner)
};
constexpr int kTooSoon = 1, kTooLong = 2;

// A pass: the level reaches enterDb, and ends when it is back at exitDb. Both
// are fixed levels, not relative to the floor: on a small indoor track the quad
// is always near, and reflections make the floor jump. The floor is only shown.
class PassDetector {
public:
    void configure(float enterDb, float exitDb, float minLapS);
    void reset();
    void newSession() { haveLap_ = false; }
    // One reading (t seconds, dB). Returns true with *out filled at the end of a pass.
    bool push(double t, float db, Pass* out);
    float level() const { return v_; }
    float floorDb() const { return floor_; }
    float above() const { return init_ ? v_ - floor_ : 0; }
    bool inPass() const { return inPass_; }
    float enterDb() const { return enter_; }
    float exitDb() const { return exit_; }

private:
    float enter_ = 30, exit_ = 25, minLap_ = 3;
    float smoothS_ = 0.02f, maxPassS_ = 2.5f, plateauDb_ = 2;
    bool init_ = false, inPass_ = false, haveLap_ = false;
    float v_ = 0, floor_ = 0, peak_ = 0;
    double lastT_ = 0, start_ = 0, lastLapT_ = 0;
    // The pass's readings (ms since start_, level in centi-dB), for its
    // plateau: 4 bytes each, at most one per millisecond (one channel
    // scanned alone gives several thousand readings/s), so 2600 cover maxPassS_.
    static constexpr int kMaxSamples = 2600;
    uint16_t* st_ = nullptr;
    int16_t* sv_ = nullptr;
    int ns_ = 0;
};

// Lap times of one channel.
class Session {
public:
    static constexpr int kKeep = 100;
    // What is kept in flash: the lap times (a ring of kKeep), not the timing
    // reference (after a restart the next pass starts a new lap).
    struct Stored {
        int32_t total;
        float best;
        float times[kKeep];
    };
    void exportTo(Stored& s) const;
    void importFrom(const Stored& s);
    int kept() const { return total_ < kKeep ? total_ : kKeep; }   // laps lap(k) can return
    void clear();
    // A counted pass at t. Returns the new lap's time (s), or a negative
    // value for the first pass (lap 1 starts).
    float pass(double t);
    bool started() const { return started_; }
    double lastPassT() const { return lastT_; }
    int count() const { return total_; }          // laps completed
    float lap(int k) const;                         // k = 0: the latest
    float best() const { return best_; }
    float last() const { return total_ ? lap(0) : -1; }

private:
    bool started_ = false;
    double lastT_ = 0;
    float times_[kKeep];
    int total_ = 0;
    float best_ = -1;
};

}  // namespace laps
