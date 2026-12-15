// gate-rssi: ESP RSSI of the two-board gate. XIAO ESP32-C5, no screen, nothing
// to set up: it starts timing as soon as it is powered.
//
// The ESP32-C5's own 5 GHz receiver measures the four race channels of
// Raceband, R1 R3 R6 R7, in turn (radio.cpp tunes it, meter.cpp measures).
// Each channel has its own gate detector (laps.cpp) and its own laps, so the
// channel the quad flies on is the one that counts, and two quads on two
// channels are timed apart.
//
// Each result goes out on D4 (GPIO23, UART1, 115200 baud) as one text line
// to ESP WiFi (../gate-wifi), which posts it to the radio's ELRS backpack:
//   "R3 L1 GO"             first pass on R3: lap 1 starts
//   "R3 L2 23.41 B22.90"   lap 2 on R3 took 23.41 s, the best is 22.90 s
//
// Lines starting with # are for the gate's web page: live levels and the
// detector settings (../gate-wifi/src/calib.h has the format). ESP WiFi keeps the
// settings and sends them here on D5 after every restart.
//
// Wiring: ESP RSSI D4 -> ESP WiFi D5, ESP WiFi D4 -> ESP RSSI D5, GND - GND.
// Yellow LED (GPIO27): on = scanning, fast blink = a lap just counted,
// double flash = the radio did not come up.
// USB console (framed, python mp.py --port COMx console), optional:
// status | enter DB | exit DB | minlap S | clear | pass R1|R3|R6|R7 | restart.
// enter, exit and minlap set all channels, until the next restart; a channel
// calibrated on the web page gets its own settings back at once.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "dump.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "laps.h"
#include "link.h"
#include "meter.h"
#include "radio.h"
#include "reset.h"
#include "status_led.h"

using hostlink::say;

namespace {

// ---- channels and settings (fixed: nothing to set up) ----------------------------
constexpr int kCh = 4;
constexpr const char* kNames[kCh] = {"R1", "R3", "R6", "R7"};
constexpr int kMhz[kCh] = {5658, 5732, 5843, 5880};

struct Settings {
    float enterDb = 30;    // a pass starts at this level (noise is about -2, overload 54)
    float exitDb = 25;     // and ends when it falls back to this
    float minLapS = 5;     // passes sooner than this after the last lap are ignored
} settings[kCh];
constexpr int kGain = 30;

float clampf(float v, float lo, float hi) { return !(v >= lo) ? lo : v > hi ? hi : v; }

// ---- output to ESP WiFi (UART1, D4) ---------------------------------------------------
constexpr uart_port_t kPort = UART_NUM_1;
constexpr int kTxGpio = 23;   // XIAO D4
constexpr int kRxGpio = 24;   // XIAO D5
constexpr int kBaud = 115200;
bool uartOk = false;
uint32_t linesSent = 0, linesDropped = 0;

void uartBegin() {
    uart_config_t c = {};
    c.baud_rate = kBaud;
    c.data_bits = UART_DATA_8_BITS;
    c.parity = UART_PARITY_DISABLE;
    c.stop_bits = UART_STOP_BITS_1;
    c.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    c.source_clk = UART_SCLK_DEFAULT;
    uartOk = uart_driver_install(kPort, 256, 1024, 0, nullptr, 0) == ESP_OK &&
             uart_param_config(kPort, &c) == ESP_OK &&
             uart_set_pin(kPort, kTxGpio, kRxGpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK;
    gpio_pullup_en((gpio_num_t)kRxGpio);
}

// One result line to ESP WiFi (and to the USB console).
void sendLine(const char* text) {
    char line[48];
    int n = snprintf(line, sizeof line, "%s\n", text);
    size_t freeBytes = 0;
    if (!uartOk || n <= 0 || uart_get_tx_buffer_free_size(kPort, &freeBytes) != ESP_OK || freeBytes < (size_t)n) {
        ++linesDropped;
    } else {
        uart_write_bytes(kPort, line, (size_t)n);
        ++linesSent;
    }
    say("-> %s\n", text);
}

// ---- radio / scanner (four channels) -------------------------------------------------
constexpr int kOffsetMhz = 10;     // the pilot sits this far above the LO
constexpr int kScanSamples = 256;  // per dump (the multi-pilot node scan's size)
constexpr int kCheckSamples = 2048;
constexpr int kHopSkip = 3;
constexpr int kYieldEvery = 50;

mp::BandMeter scanMeter, checkMeter;
mp::PilotFilter filt[kCh];
laps::PassDetector det[kCh];
int gain = kGain;
bool radioOk = false;
char bootReport[200];

struct Live {
    volatile float above = 0, level = 0, peak = 0;
    volatile float wireAbove = -99, wireLevel = -99;   // highest since the last #V line
    volatile bool inPass = false;
} live[kCh];
volatile uint32_t scanRate = 0, scanFailed = 0;   // readings per second per channel
volatile bool wantReconfig = false;
QueueHandle_t passes;   // laps::Pass, any channel

bool dumpLooksLive(int mhz) {
    mp::MeterResult r;
    int64_t t;
    bool fb;
    radio::forceGain(gain);
    radio::hop(mhz - kOffsetMhz);
    esp_rom_delay_us(2000);
    bool ok = dump::capture(kCheckSamples, dump::Mode::Stock, &t, &fb);
    if (ok) checkMeter.measure(dump::words(), gain, r);
    return ok && r.db > -20 && r.gainMismatch == 0;
}

bool bringUp() {
    bool wifi = radio::begin(1);
    if (!scanMeter.configure(kScanSamples, kOffsetMhz * 1000000) ||
        !checkMeter.configure(kCheckSamples, kOffsetMhz * 1000000))
        return false;
    if (gain > radio::gainMax()) gain = radio::gainMax();
    bool live1 = wifi && dumpLooksLive(kMhz[0]);
    radio::txOff();
    bool live2 = wifi && dumpLooksLive(kMhz[0]);
    bool rxon = false;
    if (wifi && !live2) {
        radio::rxOn();
        rxon = true;
        live2 = dumpLooksLive(kMhz[0]);
    }
    snprintf(bootReport, sizeof bootReport, "wifi=%d gainmax=%d live plain=%d txoff=%d rxon=%d\n", wifi,
             radio::gainMax(), live1, live2, rxon);
    return wifi && live2 && dump::seed(kCheckSamples);
}

void configureAll() {
    for (int ch = 0; ch < kCh; ++ch)
        det[ch].configure(settings[ch].enterDb, settings[ch].exitDb, settings[ch].minLapS);
}

// Each cycle visits R1, R3, R6 and R7 in turn: every channel is timed all the time.
void scanTask(void*) {
    radioOk = bringUp();
    configureAll();
    uint32_t cycles = 0, count = 0;
    int64_t rateT0 = esp_timer_get_time();
    for (;;) {
        if (!radioOk) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (wantReconfig) {
            wantReconfig = false;
            configureAll();
        }
        for (int ch = 0; ch < kCh; ++ch) {
            radio::hopNoWait(kMhz[ch] - kOffsetMhz, nullptr, kHopSkip);
            radio::forceGain(gain);
            int64_t tm = 0;
            bool fb = false;
            if (!dump::capture(kScanSamples, dump::Mode::Direct, &tm, &fb)) {
                scanFailed = scanFailed + 1;
                continue;
            }
            float db = scanMeter.power((const uint32_t*)dump::words());
            float m = filt[ch].push(db, 1.0f);   // median of 3: drops single-dump spikes
            laps::Pass p;
            if (det[ch].push(tm / 1e6, m, &p)) p.channel = ch, xQueueSend(passes, &p, 0);
            float a = det[ch].above();
            live[ch].above = a;
            live[ch].level = det[ch].level();
            live[ch].inPass = det[ch].inPass();
            if (a > live[ch].peak) live[ch].peak = a;
            if (a > live[ch].wireAbove) live[ch].wireAbove = a;
            if (live[ch].level > live[ch].wireLevel) live[ch].wireLevel = live[ch].level;
        }
        ++count;
        int64_t now = esp_timer_get_time();
        if (now - rateT0 >= 1000000) {
            scanRate = (uint32_t)(count * 1000000LL / (now - rateT0));
            count = 0;
            rateT0 = now;
        }
        if (++cycles % kYieldEvery == 0) vTaskDelay(1);
    }
}

// ---- laps -------------------------------------------------------------------------------
laps::Session sessions[kCh];
uint32_t rejectedSoon = 0, rejectedLong = 0;

// "23.41" under 100 s, "1:42.3" from there on.
void fmtTime(float s, char* out, size_t cap) {
    if (s < 0) snprintf(out, cap, "-");
    else if (s < 100) snprintf(out, cap, "%.2f", s);
    else snprintf(out, cap, "%d:%04.1f", (int)(s / 60), s - 60 * (int)(s / 60));
}

void onPass(const laps::Pass& p) {
    int ch = p.channel;
    if (ch < 0 || ch >= kCh) return;
    if (p.rejected) {
        ++(p.rejected == laps::kTooSoon ? rejectedSoon : rejectedLong);
        say("%s pass rejected (%s): peak %+.1f dB, %.2f s\n", kNames[ch],
            p.rejected == laps::kTooSoon ? "too soon" : "too long", p.peakDb, p.durationS);
        return;
    }
    statusled::activity();
    laps::Session& s = sessions[ch];
    float lap = s.pass(p.t);
    char t[40];
    if (lap < 0) {
        snprintf(t, sizeof t, "%s L1 GO", kNames[ch]);
    } else {
        char last[12], best[12];
        fmtTime(lap, last, sizeof last);
        fmtTime(s.best(), best, sizeof best);
        snprintf(t, sizeof t, "%s L%d %s B%s", kNames[ch], s.count(), last, best);
        say("%s lap %d: %.3f s (best %.3f) peak %+.1f dB, pass %.2f s\n", kNames[ch], s.count(), lap, s.best(),
            p.peakDb, p.durationS);
    }
    sendLine(t);
}

void status() {
    say("gate-rssi  radio %s  %lu readings/s per channel  failed %lu  heap %lu\n"
        "gain %d | D4 115200: %s, lines sent %lu, dropped %lu\n"
        "rejected: too soon %lu, too long %lu\n",
        radioOk ? "ok" : "FAILED", (unsigned long)scanRate, (unsigned long)scanFailed,
        (unsigned long)esp_get_free_heap_size(), gain, uartOk ? "on" : "NOT STARTED",
        (unsigned long)linesSent, (unsigned long)linesDropped, (unsigned long)rejectedSoon,
        (unsigned long)rejectedLong);
    for (int ch = 0; ch < kCh; ++ch) {
        say("  %s %d MHz: level %.1f dB, over floor %+.1f (peak since last status %+.1f), in pass %d | "
            "laps %d, last %.3f, best %.3f | enter %.1f exit %.1f minlap %.1f\n",
            kNames[ch], kMhz[ch], live[ch].level, live[ch].above, live[ch].peak, live[ch].inPass,
            sessions[ch].count(), sessions[ch].last(), sessions[ch].best(), settings[ch].enterDb,
            settings[ch].exitDb, settings[ch].minLapS);
        live[ch].peak = live[ch].above;
    }
    say("%s", bootReport);
}

void reconfigure(int ch) {
    Settings& s = settings[ch];
    s.enterDb = clampf(s.enterDb, 2, 60);
    s.exitDb = clampf(s.exitDb, 1, s.enterDb - 0.5f);
    s.minLapS = clampf(s.minLapS, 1, 120);
    wantReconfig = true;
    say("%s enter %.1f exit %.1f minlap %.1f (until restart)\n", kNames[ch], s.enterDb, s.exitDb, s.minLapS);
}

// ---- calibration link with ESP WiFi (its src/calib.h: the format) ------------------------
int tenths(float v) { return (int)lroundf(clampf(v, -99, 200) * 10); }

// Not through sendLine(): these are not results, and one lost is no loss.
void sendInfo(const char* line, int n) {
    size_t freeBytes = 0;
    if (uartOk && uart_get_tx_buffer_free_size(kPort, &freeBytes) == ESP_OK && freeBytes > (size_t)n + 128)
        uart_write_bytes(kPort, line, (size_t)n);
}

void sendSettings(int ch) {
    int e = tenths(settings[ch].enterDb), x = tenths(settings[ch].exitDb), m = (int)lroundf(settings[ch].minLapS * 10);
    char l[48];
    sendInfo(l, snprintf(l, sizeof l, "#S %d %d %d %d %d\n", ch, e, x, m, ch + e + x + m));
}

void sendLevels() {
    char l[80] = "#V";
    int n = 2, sum = 0;
    for (int ch = 0; ch < kCh; ++ch) {
        int a = tenths(live[ch].wireAbove), v = tenths(live[ch].wireLevel);
        live[ch].wireAbove = live[ch].wireLevel = -99;
        n += snprintf(l + n, sizeof l - n, " %d %d", a, v);
        sum += a + v;
    }
    n += snprintf(l + n, sizeof l - n, " %d\n", sum);
    sendInfo(l, n);
}

void readSettings() {
    static char rx[64];
    static int len = 0;
    uint8_t b[64];
    int n = uartOk ? uart_read_bytes(kPort, b, sizeof b, 0) : 0;
    for (int i = 0; i < n; ++i) {
        if (b[i] != '\n') {
            if (len < (int)sizeof rx - 1) rx[len++] = (char)b[i];
            continue;
        }
        rx[len] = 0;
        len = 0;
        int ch, e, x, m, sum, end = 0;
        const char* l = strstr(rx, "SET ");   // noise may sit in front of it
        if (!l || sscanf(l, "SET %d %d %d %d %d%n", &ch, &e, &x, &m, &sum, &end) != 5 || l[end] ||
            ch + e + x + m != sum || ch < 0 || ch >= kCh)
            continue;
        settings[ch].enterDb = e / 10.0f;
        settings[ch].exitDb = x / 10.0f;
        settings[ch].minLapS = m / 10.0f;
        reconfigure(ch);
        sendSettings(ch);
    }
}

void handleLine(char* line) {
    char* cmd = strtok(line, " ");
    if (!cmd) return;
    char* arg = strtok(nullptr, "");
    float f = arg ? (float)atof(arg) : 0;
    if (!strcmp(cmd, "status")) {
        status();
    } else if (!strcmp(cmd, "enter") && arg) {
        for (int ch = 0; ch < kCh; ++ch) settings[ch].enterDb = f, reconfigure(ch);
    } else if (!strcmp(cmd, "exit") && arg) {
        for (int ch = 0; ch < kCh; ++ch) settings[ch].exitDb = f, reconfigure(ch);
    } else if (!strcmp(cmd, "minlap") && arg) {
        for (int ch = 0; ch < kCh; ++ch) settings[ch].minLapS = f, reconfigure(ch);
    } else if (!strcmp(cmd, "clear")) {
        for (int ch = 0; ch < kCh; ++ch) sessions[ch].clear(), det[ch].newSession();
        sendLine("READY");
    } else if (!strcmp(cmd, "pass")) {   // test: a gate pass now, "pass R3" (R1 without a channel)
        int ch = 0;
        for (int i = 0; arg && i < kCh; ++i)
            if (!strcmp(arg, kNames[i])) ch = i;
        laps::Pass p = {esp_timer_get_time() / 1e6, 15, 0.3f, 0, ch};
        xQueueSend(passes, &p, 0);
        say("pass injected on %s\n", kNames[ch]);
    } else if (!strcmp(cmd, "restart")) {
        say("restarting\n");
        fullReset();
    } else {
        say("commands: status | enter DB | exit DB | minlap S | clear | pass R1|R3|R6|R7 | restart\n");
    }
}

}  // namespace

extern "C" void app_main(void) {
    hostlink::begin();
    statusled::begin();
    statusled::update(true, false);
    uartBegin();
    passes = xQueueCreate(16, sizeof(laps::Pass));
    // This task sits above the scanner, so the console and the UART run on time;
    // the scanner takes all the time left.
    xTaskCreate(scanTask, "scan", 8192, nullptr, 10, nullptr);
    vTaskPrioritySet(nullptr, 11);
    for (;;) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        if (const char* l = hostlink::pollLine()) {
            static char copy[128];
            strncpy(copy, l, sizeof copy - 1);
            copy[sizeof copy - 1] = 0;
            handleLine(copy);
        }
        laps::Pass p;
        while (xQueueReceive(passes, &p, 0) == pdTRUE) onPass(p);
        readSettings();
        static uint32_t infoAt = 0, infoN = 0;
        if (radioOk && now - infoAt >= 100) {
            infoAt = now;
            if (++infoN % 5 == 0) sendSettings(infoN / 5 % kCh);
            sendLevels();
        }
        statusled::update(true, !radioOk && now > 3000);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
