// Laps kept per channel and per battery, and the best runs among them.
// No Arduino in here, so it can be tested on a PC.
//
// Everything is one list of events in the order they happened: a start (the
// first pass, its time is no lap), a lap, or a battery change. A lap deleted on
// the page stays in the list as kMerged: its pass did not count, so its time
// belongs to the next lap of the channel (5, 1, 6 becomes 5, 7). The same list
// is the file in flash; reading it back rebuilds the state.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

namespace battery {

constexpr int kCh = 4;
constexpr const char* kNames[kCh] = {"R1", "R3", "R6", "R7"};

enum Kind : uint8_t { kStart = 'G', kLap = 'L', kChange = 'N', kMerged = 'M' };
struct Event {
    uint32_t ms;   // lap time
    uint8_t kind;
    uint8_t ch;
};

// Best results of one battery, or of all. Sums of laps flown one after
// another; 0: none yet. firstN is the number of the run's first lap.
struct Best {
    int number = 0;   // battery 1, 2, ... (0: all)
    int laps = 0;
    uint32_t one = 0, two = 0, three = 0;
    int first1 = 0, first2 = 0, first3 = 0;
};

inline int channelOf(const char* name) {
    for (int i = 0; i < kCh; ++i)
        if (!strncmp(name, kNames[i], 2)) return i;
    return -1;
}

// "23.41" or "1:42.3" in ms, 0 if it is neither.
inline uint32_t parseMs(const char* t) {
    char* end;
    double s = strtod(t, &end);
    if (end == t) return 0;
    if (*end == ':') s = s * 60 + strtod(end + 1, &end);
    return *end || s <= 0 || s > 36000 ? 0 : (uint32_t)(s * 1000 + 0.5);
}

inline void formatMs(uint32_t ms, char* out, size_t cap) {
    uint32_t cs = (ms + 5) / 10;
    if (cs < 10000) snprintf(out, cap, "%lu.%02lu", (unsigned long)(cs / 100), (unsigned long)(cs % 100));
    else snprintf(out, cap, "%lu:%02lu.%lu", (unsigned long)(cs / 6000), (unsigned long)(cs / 100 % 60), (unsigned long)(cs / 10 % 10));
}

// A lap in the ranking of a channel.
struct Ranked {
    uint32_t ms;
    int battery, lap;
};

class Log {
public:
    static constexpr size_t kMax = 4000;
    std::vector<Event> events;

    bool full() const { return events.size() >= kMax; }
    bool add(Event e) {
        if (full() || e.ch >= kCh) return false;
        events.push_back(e);
        return true;
    }

    // Calls f(event, index) for the channel's events, oldest first, with the
    // deleted laps left out and their times added to the laps after them.
    template <class F>
    void each(int ch, F f) const {
        uint32_t carry = 0;
        for (size_t i = 0; i < events.size(); ++i) {
            Event e = events[i];
            if (e.ch != ch) continue;
            if (e.kind == kMerged) {
                carry += e.ms;
                continue;
            }
            if (e.kind == kLap) e.ms += carry;
            carry = 0;
            f(e, i);
        }
    }

    // Deletes lap n (1 = the first) of the channel's current battery. ms is the
    // time the caller saw: false if the list has changed since. *at: its event.
    bool remove(int ch, int n, uint32_t ms, size_t* at) {
        int lap = 0;
        bool found = false;
        each(ch, [&](const Event& e, size_t i) {
            if (e.kind == kChange) lap = 0, found = false;
            if (e.kind == kLap && ++lap == n) found = e.ms == ms, *at = i;
        });
        if (found) events[*at].kind = kMerged;
        return found;
    }

    // Laps were deleted in the channel's current battery.
    bool edited(int ch) const {
        for (size_t i = events.size(); i-- > 0;) {
            if (events[i].ch != ch) continue;
            if (events[i].kind == kMerged) return true;
            if (events[i].kind == kChange) return false;
        }
        return false;
    }

    // A battery change with no pass after it yet: the next time from the gate
    // includes the change and is the start, not a lap.
    bool awaitingStart(int ch) const {
        for (size_t i = events.size(); i-- > 0;)
            if (events[i].ch == ch) return events[i].kind == kChange;
        return true;
    }

    // One line of the gate ("R3 L1 GO", "R3 L2 23.41 B22.90") as an event.
    bool parse(const char* line, Event& e) const {
        int lap = 0;
        char name[4] = "", value[16] = "";
        if (sscanf(line, "%3s L%d %15s", name, &lap, value) != 3) return false;
        int ch = channelOf(name);
        if (ch < 0) return false;
        uint32_t ms = strcmp(value, "GO") ? parseMs(value) : 0;
        if (!ms && strcmp(value, "GO")) return false;
        e = {ms, (uint8_t)(ms && !awaitingStart(ch) ? kLap : kStart), (uint8_t)ch};
        if (e.kind == kStart) e.ms = 0;
        return true;
    }

    // The batteries of a channel, oldest first. The last one is the current.
    std::vector<Best> batteries(int ch) const {
        std::vector<Best> out(1);
        out[0].number = 1;
        uint32_t last = 0, before = 0;   // the two laps ahead of this one, 0 after a start
        each(ch, [&](const Event& e, size_t) {
            if (e.kind == kChange) {
                Best b;
                b.number = out.back().number + 1;
                out.push_back(b);
            }
            if (e.kind != kLap) {
                last = before = 0;
                return;
            }
            Best& b = out.back();
            int n = ++b.laps;
            if (!b.one || e.ms < b.one) b.one = e.ms, b.first1 = n;
            if (last && (!b.two || last + e.ms < b.two)) b.two = last + e.ms, b.first2 = n - 1;
            if (before && (!b.three || before + last + e.ms < b.three)) b.three = before + last + e.ms, b.first3 = n - 2;
            before = last;
            last = e.ms;
        });
        return out;
    }

    // The n fastest laps of a channel over all batteries, fastest first. Of
    // equal times the earlier one is ahead.
    std::vector<Ranked> ranking(int ch, size_t n) const {
        std::vector<Ranked> out;
        int bat = 1, lap = 0;
        each(ch, [&](const Event& e, size_t) {
            if (e.kind == kChange) ++bat, lap = 0;
            if (e.kind != kLap) return;
            ++lap;
            size_t at = out.size();
            while (at > 0 && e.ms < out[at - 1].ms) --at;
            if (at >= n) return;
            out.insert(out.begin() + at, Ranked{e.ms, bat, lap});
            if (out.size() > n) out.pop_back();
        });
        return out;
    }

    // The laps of the current battery, oldest first.
    std::vector<uint32_t> currentLaps(int ch) const {
        std::vector<uint32_t> out;
        each(ch, [&](const Event& e, size_t) {
            if (e.kind == kChange) out.clear();
            if (e.kind == kLap) out.push_back(e.ms);
        });
        return out;
    }
};

// The best of all batteries; number is that battery's, per result.
struct Record {
    uint32_t one = 0, two = 0, three = 0;
    int in1 = 0, in2 = 0, in3 = 0;
};
inline Record record(const std::vector<Best>& all) {
    Record r;
    for (const Best& b : all) {
        if (b.one && (!r.one || b.one < r.one)) r.one = b.one, r.in1 = b.number;
        if (b.two && (!r.two || b.two < r.two)) r.two = b.two, r.in2 = b.number;
        if (b.three && (!r.three || b.three < r.three)) r.three = b.three, r.in3 = b.number;
    }
    return r;
}

// The pack voltage in an MSP packet of the backpack's telemetry broadcast
// (a CRSF battery frame inside), in tenths of a volt; -1: another packet.
inline int packetVoltage(const uint8_t* p, int n) {
    // $ X < flags | function 0x0011 | size | CRSF: address, length, type 8, volts
    if (n < 13 || p[0] != '$' || p[1] != 'X' || p[4] != 0x11 || p[5] != 0 || p[10] != 0x08) return -1;
    return p[11] << 8 | p[12];
}

// Tells a fresh pack from the voltage the quad reports: the readings stop
// (unplugged) and come back higher, at about 4.2 V per cell.
class PackWatch {
public:
    static constexpr uint32_t kGapMs = 3000;
    static constexpr float kFullCell = 4.05f, kRise = 1.04f;

    float volts() const { return n_ ? last_[(n_ - 1) % 5] / 10.0f : 0; }
    bool fresh(uint32_t now) const { return n_ && now - at_ < 5000; }

    // One reading. True once for each new full pack.
    bool feed(int tenths, uint32_t now) {
        if (tenths < 25) return false;   // under 2.5 V: no pack, only USB
        if (n_ && now - at_ > kGapMs) {
            before_ = median();
            n_ = 0;
        }
        at_ = now;
        last_[n_ % 5] = tenths;
        if (++n_ != 5) return false;   // decided once, when the voltage has settled
        int v = median();
        if (v > top_ || v < before_ * 0.8f) top_ = v;   // a smaller pack starts over
        int cells = (int)(top_ / 44.0f) + 1;
        bool full = v / 10.0f / cells >= kFullCell;
        return full && v >= before_ * kRise;   // before_ is 0 after a start of this board
    }

private:
    int median() const {
        int a[5], n = n_ < 5 ? (int)n_ : 5;
        for (int i = 0; i < n; ++i) {
            int x = last_[i], k = i;
            for (; k > 0 && a[k - 1] > x; --k) a[k] = a[k - 1];
            a[k] = x;
        }
        return a[n / 2];
    }
    int last_[5] = {};
    uint32_t n_ = 0, at_ = 0;
    int before_ = 0, top_ = 0;
};

}  // namespace battery
