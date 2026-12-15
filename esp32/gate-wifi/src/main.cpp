// gate-wifi: ESP WiFi of the two-board gate. XIAO ESP32-C5, Arduino.
//
//   ESP RSSI (../gate-rssi) times the laps on R1 R3 R6 R7 and sends each result
//   as a text line on its D4 (115200 baud), e.g. "R3 L2 23.41 B22.90".
//   This board reads the lines on D5 (GPIO24), keeps the laps of all four
//   channels per battery (battery.h, in flash as /laps.txt) and posts those of
//   one of them, the OSD channel, to the radio's ELRS backpack, numbered from
//   1 in each battery:  POST http://<backpack>/text  t=R3 L2 23.41 B22.90
//   The backpack (firmware lap-text) passes it to EdgeTX as trainer inputs,
//   the TxtTest widget lists it.
//
// Wi-Fi: this board is the access point (2.4 GHz, kSsid / kWifiPass). The
// backpack joins it as its "home network", a phone joins it for the page at
// http://192.168.4.1. The backpack's address is not set anywhere: every
// device that gets an address here is asked for /config, and the one that
// answers like an ELRS backpack is it. "READY" goes out once it is found.
// A backpack that was on before this board has opened its own network and
// stays there: after 15 s without it this board visits that network and tells
// it to join ours. Its name is picked on the page; without one none is visited.
//
// Gate sensitivity (calib.h): set per channel on the page, kept here and sent
// to ESP RSSI on D4, which repeats it back.
//
// Wiring: ESP RSSI D4 -> ESP WiFi D5, ESP WiFi D4 -> ESP RSSI D5, GND - GND (5V - 5V if one USB feeds both).
// New battery: the backpack (Backpack Telemetry = WiFi) broadcasts the quad's
// telemetry on this network; a pack that comes back full starts a new battery
// on the OSD channel. The button on the page does it for the channel shown.
//
// Each phone shows the channel picked on it (kept in the phone); the OSD
// channel is a setting of this board.
//
// USB console (115200), optional: status | send TEXT | line TEXT (as if ESP RSSI
// had sent it) | gate R1 DB MINLAP (sensitivity) | new (battery) | clear (all laps).
#include <Arduino.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkUdp.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "battery.h"
#include "calib.h"
#include "page.h"

namespace {

constexpr int kRxPin = 24;   // XIAO D5
constexpr int kTxPin = 23;   // XIAO D4: the gate's settings, to ESP RSSI
constexpr int kBaud = 115200;
const char* kSsid = "LabTimer";
const char* kWifiPass = "labtimer1";   // 8 characters or more
constexpr int kChannel = 6;
// The backpack's own network starts with this. Only the one picked on the page
// is visited: no one else's backpack is touched.
const char* kBackpackPrefix = "ExpressLRS TX Backpack";
const char* kBackpackPass = "expresslrs";
const char* kBackpackHost = "10.0.0.1";

constexpr size_t kMaxText = 32;   // the backpack takes at most 32 characters

// ---- finding the backpack -------------------------------------------------------------
// Addresses handed out by our DHCP server. Filled by the Wi-Fi event task,
// read by the sender task: single 32-bit words, a stale one only costs a probe.
constexpr int kMaxStations = 8;   // the backpack and 7 phones: the DHCP server has 8 addresses
constexpr int kMaxClients = 16;
volatile uint32_t clients[kMaxClients] = {};
volatile uint32_t backpackIp = 0;   // 0: not found
uint32_t timesFound = 0;

void onIpAssigned(arduino_event_id_t, arduino_event_info_t info) {
    static int next = 0;
    uint32_t ip = info.wifi_ap_staipassigned.ip.addr;
    for (uint32_t c : clients)
        if (c == ip) return;
    clients[next] = ip;
    next = (next + 1) % kMaxClients;
}

bool isBackpack(uint32_t ip) {
    HTTPClient http;
    http.setConnectTimeout(700);
    http.setTimeout(1000);
    if (!http.begin("http://" + IPAddress(ip).toString() + "/config")) return false;
    bool yes = false;
    if (http.GET() == 200 && http.getSize() < 2048) {
        String body = http.getString();
        yes = body.indexOf("\"product_name\"") >= 0 && body.indexOf("\"mode\"") >= 0;
    }
    http.end();
    return yes;
}

void findBackpack() {
    for (uint32_t ip : clients) {
        if (ip && isBackpack(ip)) {
            backpackIp = ip;
            ++timesFound;
            Serial.printf("backpack found at %s\n", IPAddress(ip).toString().c_str());
            return;
        }
    }
}

// Fetches the backpack from its own network. The first try only tells it to
// join its saved home network, later ones also save ours as that network.
SemaphoreHandle_t radioLock;       // guards the two below: loop() and the sender task
char radioName[33] = "";           // the picked network, "" for none
String radiosFound;                // the last scan, as a JSON list
volatile bool scanWanted = false, scanned = false;

String jsonText(const char* s) {
    String out = "\"";
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') out += '\\';
        if ((unsigned char)*s >= 32) out += *s;
    }
    return out + "\"";
}

// Backpacks that have their own network on right now.
void scanRadios() {
    WiFi.mode(WIFI_AP_STA);
    int n = WiFi.scanNetworks(false, false, false, 120);
    String list;
    for (int i = 0; i < n; ++i) {
        String name = WiFi.SSID(i);
        if (!name.startsWith(kBackpackPrefix) || name.length() > 32) continue;
        String item = jsonText(name.c_str());
        if (list.indexOf(item) < 0) list += (list.length() ? "," : "") + item;
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_AP);
    xSemaphoreTake(radioLock, portMAX_DELAY);
    radiosFound = list;
    xSemaphoreGive(radioLock);
    scanned = true;
    scanWanted = false;
}

volatile uint32_t fetchTries = 0;
char fetchResult[48] = "not needed";

void fetchBackpack() {
    char name[33];
    xSemaphoreTake(radioLock, portMAX_DELAY);
    strlcpy(name, radioName, sizeof name);
    xSemaphoreGive(radioLock);
    if (!name[0]) {
        strlcpy(fetchResult, "no radio picked on the page", sizeof fetchResult);
        return;
    }
    fetchTries = fetchTries + 1;
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(name, kBackpackPass);
    for (int i = 0; i < 80 && WiFi.status() != WL_CONNECTED; ++i) vTaskDelay(pdMS_TO_TICKS(100));
    if (WiFi.status() != WL_CONNECTED) {
        strlcpy(fetchResult, "its own network not found", sizeof fetchResult);
    } else {
        HTTPClient http;
        http.setConnectTimeout(2000);
        http.setTimeout(2000);
        int code;
        if (fetchTries == 1) {
            http.begin(String("http://") + kBackpackHost + "/connect");
            code = http.GET();
        } else {
            http.begin(String("http://") + kBackpackHost + "/sethome");
            http.addHeader("Content-Type", "application/x-www-form-urlencoded");
            code = http.POST(String("network=") + kSsid + "&password=" + kWifiPass);
        }
        http.end();
        snprintf(fetchResult, sizeof fetchResult, "told to join us, answer %d", code);
    }
    WiFi.disconnect();
    WiFi.mode(WIFI_AP);
    Serial.printf("backpack fetch %lu: %s\n", (unsigned long)fetchTries, fetchResult);
}

// ---- sending to the backpack (own task: a slow HTTP call never stalls the UART) ------
struct Msg {
    char text[kMaxText + 1];
};
QueueHandle_t outbox;
uint32_t linesIn = 0, dropped = 0;
volatile uint32_t sentOk = 0, sentFail = 0;
char lastReply[64] = "-";

String formEncode(const char* s) {
    String body;
    for (; *s; ++s) {
        char ch = *s;
        if (isalnum((unsigned char)ch) || ch == '.' || ch == '-' || ch == '_') body += ch;
        else if (ch == ' ') body += '+';
        else {
            char hex[4];
            snprintf(hex, sizeof hex, "%%%02X", (unsigned char)ch);
            body += hex;
        }
    }
    return body;
}

// The HTTP status, or a negative HTTPClient error.
int postText(uint32_t ip, const char* text) {
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(1500);
    if (!http.begin("http://" + IPAddress(ip).toString() + "/text")) return -1;
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    int code = http.POST("t=" + formEncode(text));
    String reply = code > 0 ? http.getString() : http.errorToString(code);
    http.end();
    snprintf(lastReply, sizeof lastReply, "%d %s", code, reply.c_str());
    return code;
}

// The backpack shows a text in parts of 7 characters, ~300 ms each, three
// times over, and a new text cuts the current one off. So two rounds are
// left to finish before the next text goes out.
uint32_t holdMs(const char* text) {
    uint32_t parts = (strlen(text) + 6) / 7;
    return 2 * parts * 300 + 200;
}

void senderTask(void*) {
    Msg m;
    bool have = false;
    int refused = 0;
    uint32_t missingSince = millis();
    for (;;) {
        if (scanWanted) scanRadios();
        if (!backpackIp) {
            findBackpack();
            if (!backpackIp) {
                if (millis() - missingSince > 15000) {
                    fetchBackpack();
                    missingSince = millis();
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;   // the results wait in the outbox
            }
        }
        if (!have) {
            have = xQueueReceive(outbox, &m, pdMS_TO_TICKS(500)) == pdTRUE;
            refused = 0;
            if (!have) continue;
        }
        int code = postText(backpackIp, m.text);
        Serial.printf("   backpack: %s\n", lastReply);
        if (code == 200) {
            sentOk = sentOk + 1;
            have = false;
            vTaskDelay(pdMS_TO_TICKS(holdMs(m.text)));
        } else if (code < 0) {
            backpackIp = 0;   // gone: look for it again, keep the text
            missingSince = millis();
            vTaskDelay(pdMS_TO_TICKS(300));
        } else if (++refused >= 3) {
            sentFail = sentFail + 1;   // it answers, but not with 200 (404: no /text)
            have = false;
        } else {
            vTaskDelay(pdMS_TO_TICKS(300));
        }
    }
}

// ---- results (loop() only) --------------------------------------------------------------
char lastText[kMaxText + 1] = "-";

// Queues a text for the backpack. With a full queue the oldest waiting text
// goes, not the new one.
void post(const char* text) {
    Msg m;
    strlcpy(m.text, text, sizeof m.text);
    strlcpy(lastText, text, sizeof lastText);
    if (xQueueSend(outbox, &m, 0) != pdTRUE) {
        Msg old;
        xQueueReceive(outbox, &old, 0);
        ++dropped;
        xQueueSend(outbox, &m, 0);
    }
    Serial.printf("-> \"%s\"\n", m.text);
}

const char* kFile = "/laps.txt";   // one event per line: kind, channel, ms
battery::Log laps;
Preferences prefs;
int osdChannel = 1;   // the one sent to the radio (index in battery::kNames)
bool fileOk = false;

void loadLaps() {
    fileOk = LittleFS.begin(true);
    File f = LittleFS.open(kFile, "r");
    while (f && f.available()) {
        char kind = 0;
        int ch = -1;
        unsigned long ms = 0;
        String l = f.readStringUntil('\n');
        // A line cut short by a power loss does not read as three fields and a ';'.
        char end = 0;
        if (sscanf(l.c_str(), "%c,%d,%lu%c", &kind, &ch, &ms, &end) == 4 && end == ';' && ch >= 0 &&
            (kind == battery::kStart || kind == battery::kLap || kind == battery::kChange ||
             kind == battery::kMerged))
            laps.add({(uint32_t)ms, (uint8_t)kind, (uint8_t)ch});
    }
    if (f) f.close();
}

// Into flash first, then (by the caller) to the radio.
bool keep(const battery::Event& e) {
    if (!laps.add(e)) return false;
    File f = LittleFS.open(kFile, "a");
    if (f) {
        f.printf("%c,%d,%lu;\n", e.kind, e.ch, (unsigned long)e.ms);
        f.close();
    } else {
        fileOk = false;
    }
    return true;
}

void postReady() {
    char t[kMaxText + 1];
    snprintf(t, sizeof t, "%s READY", battery::kNames[osdChannel]);
    post(t);
}

// A new battery on a channel. False only with a full memory.
bool newBattery(int ch) {
    if (laps.awaitingStart(ch)) return true;
    if (!keep({0, battery::kChange, (uint8_t)ch})) return false;
    if (ch == osdChannel) postReady();
    return true;
}

NetworkUDP telemetry;
constexpr uint16_t kTelemetryPort = 14550;   // the backpack's default
battery::PackWatch pack;
uint32_t packsSeen = 0, telemetryPackets = 0;

void readTelemetry() {
    uint8_t p[96];
    for (int i = 0; i < 10 && telemetry.parsePacket() > 0; ++i) {
        int n = telemetry.read(p, sizeof p);
        if ((uint32_t)telemetry.remoteIP() != backpackIp) continue;   // someone else's quad
        ++telemetryPackets;
        int v = battery::packetVoltage(p, n);
        if (v >= 0 && pack.feed(v, millis())) {
            ++packsSeen;
            Serial.printf("new pack: %.1f V\n", pack.volts());
            newBattery(osdChannel);
        }
    }
}

// The channel's latest lap, for the radio. After a deleted lap with the average
// too ("A23.15"): the radio has added up the old times.
void postLap(int ch) {
    auto all = laps.currentLaps(ch);
    char t[kMaxText + 1];
    if (all.empty()) {
        snprintf(t, sizeof t, "%s L1 GO", battery::kNames[ch]);
    } else {
        char lap[12], best[12], avg[14] = "";
        uint64_t sum = 0;
        for (uint32_t ms : all) sum += ms;
        battery::formatMs(all.back(), lap, sizeof lap);
        battery::formatMs(laps.batteries(ch).back().one, best, sizeof best);
        if (laps.edited(ch)) {
            strcpy(avg, " A");
            battery::formatMs((uint32_t)(sum / all.size()), avg + 2, sizeof avg - 2);
        }
        snprintf(t, sizeof t, "%s L%u %s B%s%s", battery::kNames[ch], (unsigned)all.size(), lap, best, avg);
    }
    post(t);
}

// Writes the whole list again, beside the old file: a power cut loses nothing.
bool saveAll() {
    const char* part = "/laps.new";
    File f = LittleFS.open(part, "w");
    if (!f) return false;
    bool ok = true;
    for (const battery::Event& e : laps.events) ok = ok && f.printf("%c,%d,%lu;\n", e.kind, e.ch, (unsigned long)e.ms) > 0;
    f.close();
    return ok && LittleFS.rename(part, kFile);
}

// ---- gate sensitivity --------------------------------------------------------------------
calib::Calib cal;

// The wire D4 -> ESP RSSI D5. That pin has a pull-up, so a connected line is
// high again soon after our own pull-down lets go. The UART must be off.
bool pulledUp(int pin) {
    int high = 0;
    for (int i = 0; i < 5; ++i) {
        pinMode(pin, INPUT_PULLDOWN);
        delay(2);
        pinMode(pin, INPUT);
        delay(2);
        high += digitalRead(pin);
    }
    return high >= 4;
}

void startUart() {
    Serial1.setRxBufferSize(1024);
    Serial1.begin(kBaud, SERIAL_8N1, kRxPin, kTxPin);
}

// Console "pins": finds a wire soldered to the wrong pin.
void showPins() {
    constexpr int kPins[] = {1, 0, 25, 7, 23, 24, 11, 12, 8, 9, 10};   // XIAO D0..D10
    Serial1.end();
    for (int i = 0; i < 11; ++i) Serial.printf("D%d(GPIO%d)=%d ", i, kPins[i], pulledUp(kPins[i]));
    Serial.println("\n1: a powered line is connected. Right: D5 = 1 (from ESP RSSI D4) and D4 = 1 (its D5).");
    startUart();
}

void sendSettings(int ch) {
    char l[48];
    cal.command(ch, l, sizeof l);
    Serial1.print(l);
}

void loadSettings() {
    for (int ch = 0; ch < calib::kCh; ++ch) {
        char key[8];
        snprintf(key, sizeof key, "level%d", ch);
        calib::Settings s;
        int v[3];
        if (prefs.getBytes(key, v, sizeof v) != sizeof v) continue;
        s.enter = v[0], s.exit = v[1], s.minLap = v[2];
        if (calib::valid(s)) cal.saved[ch] = s, cal.isSaved[ch] = true;
    }
}

bool saveSettings(int ch, const calib::Settings& s) {
    char key[8];
    snprintf(key, sizeof key, "level%d", ch);
    int v[3] = {s.enter, s.exit, s.minLap};
    cal.saved[ch] = s;
    cal.isSaved[ch] = true;
    sendSettings(ch);
    return prefs.putBytes(key, v, sizeof v) == sizeof v;
}

void onGateLine(const char* line) {
    if (line[0] == '#') {
        int resend;
        if (cal.feed(line, millis(), &resend) && resend >= 0) sendSettings(resend);
        return;
    }
    ++linesIn;
    battery::Event e;
    if (!laps.parse(line, e)) {   // noise on the wire while ESP RSSI starts, or its READY
        Serial.printf("ignored from ESP RSSI: \"%s\"\n", line);
        return;
    }
    if (cal.ignoresLaps(e.ch, millis())) {   // flown for a measurement: the next pass is a start
        newBattery(e.ch);
        return;
    }
    if (!keep(e)) {   // memory full: the lap still goes to the radio, as ESP RSSI counted it
        if (e.ch == osdChannel) post(line);
        return;
    }
    if (e.ch == osdChannel) postLap(e.ch);
}

void readLines() {
    static char rx[64];
    static size_t rxLen = 0;
    while (Serial1.available()) {
        char c = (char)Serial1.read();
        if (c == '\n' || c == '\r') {
            if (rxLen) {
                rx[rxLen] = 0;
                onGateLine(rx);
            }
            rxLen = 0;
        } else if (c >= 32 && c <= 126 && rxLen + 1 < sizeof rx) {
            rx[rxLen++] = c;
        }
    }
}

// ---- web page ----------------------------------------------------------------------------
WebServer web(80);

// The channel a request is about: its argument c, or -1.
int channelArg() {
    String c = web.arg("c");
    return c.length() == 1 && c[0] >= '0' && c[0] < '0' + battery::kCh ? c[0] - '0' : -1;
}

void sendState() {
    int channel = channelArg();
    if (channel < 0) channel = osdChannel;   // a phone that has not picked one yet
    auto all = laps.batteries(channel);
    battery::Record r = battery::record(all);
    String j = "{\"channel\":" + String(channel) + ",\"osd\":" + String(osdChannel) + ",\"names\":[";
    for (int i = 0; i < battery::kCh; ++i) j += (i ? "," : "") + jsonText(battery::kNames[i]);
    j += "],\"waiting\":" + String(laps.awaitingStart(channel) ? "true" : "false");
    j += ",\"full\":" + String(laps.full() || !fileOk ? "true" : "false") + ",\"laps\":[";
    bool first = true;
    for (uint32_t ms : laps.currentLaps(channel)) {
        if (!first) j += ",";
        first = false;
        j += ms;
    }
    char b[200];
    snprintf(b, sizeof b, "],\"record\":{\"one\":%lu,\"two\":%lu,\"three\":%lu,\"in1\":%d,\"in2\":%d,\"in3\":%d}",
             (unsigned long)r.one, (unsigned long)r.two, (unsigned long)r.three, r.in1, r.in2, r.in3);
    j += b;
    j += ",\"ranking\":[";
    first = true;
    for (const battery::Ranked& a : laps.ranking(channel, 3)) {
        snprintf(b, sizeof b, "%s{\"ms\":%lu,\"battery\":%d,\"lap\":%d}", first ? "" : ",", (unsigned long)a.ms, a.battery, a.lap);
        first = false;
        j += b;
    }
    j += "]";
    j += ",\"batteries\":[";   // newest first, 30 at most
    for (size_t i = 0; i < all.size() && i < 30; ++i) {
        const battery::Best& a = all[all.size() - 1 - i];
        snprintf(b, sizeof b,
                 "%s{\"number\":%d,\"laps\":%d,\"one\":%lu,\"two\":%lu,\"three\":%lu,\"first1\":%d,\"first2\":%d,"
                 "\"first3\":%d}",
                 i ? "," : "", a.number, a.laps, (unsigned long)a.one, (unsigned long)a.two, (unsigned long)a.three,
                 a.first1, a.first2, a.first3);
        j += b;
    }
    j += "],\"backpack\":" + String(backpackIp ? "true" : "false") + ",\"lines\":" + String(linesIn);
    j += ",\"sent\":" + String((uint32_t)sentOk) + ",\"failed\":" + String((uint32_t)sentFail);
    j += ",\"dropped\":" + String(dropped) + ",\"queued\":" + String((uint32_t)uxQueueMessagesWaiting(outbox));
    j += ",\"volts\":" + String(pack.fresh(millis()) ? pack.volts() : 0.0f, 1);
    j += ",\"last\":" + jsonText(lastText) + ",\"reply\":" + jsonText(lastReply) + "}";
    web.send(200, "application/json", j);
}

void webOsd() {
    int c = channelArg();
    if (c < 0) return web.send(400, "text/plain", "zły kanał");
    if (c != osdChannel) {
        osdChannel = c;
        prefs.putInt("channel", osdChannel);
        postReady();
    }
    web.send(200, "text/plain", "ok");
}

void sendCal() {
    int c = channelArg();
    if (c < 0) return web.send(400, "text/plain", "zły kanał");
    uint32_t ms = millis();
    const calib::Settings& s = cal.isSaved[c] ? cal.saved[c] : cal.gate[c];
    char b[400];
    snprintf(b, sizeof b,
             "{\"channel\":%d,\"live\":%s,\"level\":%d,\"enter\":%d,\"minlap\":%d,\"saved\":%s,"
             "\"confirmed\":%s,\"left\":%lu,\"what\":\"%s\",\"on\":%d,\"near\":%d,\"in\":%d}",
             c, cal.live(ms) ? "true" : "false", cal.now[c].level, s.enter, s.minLap,
             cal.isSaved[c] ? "true" : "false", cal.known[c] && cal.gate[c] == s ? "true" : "false",
             (unsigned long)cal.left(ms), cal.measuringIn() ? "in" : "near", cal.channel(), cal.near_[c].level,
             cal.in_[c].level);
    web.send(200, "application/json", b);
}

void webCal() {
    int c = channelArg();
    calib::Settings s = calib::make(lroundf(web.arg("enter").toFloat() * 10), lroundf(web.arg("minlap").toFloat() * 10));
    if (c < 0 || !calib::valid(s)) return web.send(400, "text/plain", "Próg: 2-60 dB, czas: 1-120 s");
    if (!saveSettings(c, s)) return web.send(500, "text/plain", "Nie udało się zapisać");
    web.send(200, "text/plain", "ok");
}

void webMeasure() {
    int c = channelArg();
    String w = web.arg("w");
    if (c < 0 || (w != "in" && w != "near")) return web.send(400, "text/plain", "zły kanał");
    if (cal.left(millis())) return web.send(409, "text/plain", "Trwa inny pomiar");
    if (!cal.live(millis())) return web.send(409, "text/plain", "Brak danych z ESP RSSI");
    cal.measure(c, w == "in", millis());
    web.send(200, "text/plain", "ok");
}

bool setRadio(const String& name) {
    if (name.length() > 32 || (name.length() && !name.startsWith(kBackpackPrefix))) return false;
    xSemaphoreTake(radioLock, portMAX_DELAY);
    strlcpy(radioName, name.c_str(), sizeof radioName);
    xSemaphoreGive(radioLock);
    fetchTries = 0;
    prefs.putString("radio", name);
    return true;
}

void sendRadios() {
    if (web.hasArg("scan")) scanned = false, scanWanted = true;
    xSemaphoreTake(radioLock, portMAX_DELAY);
    String j = "{\"name\":" + jsonText(radioName) + ",\"found\":[" + radiosFound + "]";
    xSemaphoreGive(radioLock);
    j += ",\"scanning\":" + String(scanWanted ? "true" : "false") + ",\"scanned\":" + String(scanned ? "true" : "false") + "}";
    web.send(200, "application/json", j);
}

void webRadio() {
    if (!setRadio(web.arg("n"))) return web.send(400, "text/plain", "zła nazwa");
    web.send(200, "text/plain", "ok");
}

void webBattery() {
    int c = channelArg();
    if (c < 0) return web.send(400, "text/plain", "zły kanał");
    if (!newBattery(c)) return web.send(507, "text/plain", "pamięć pełna");
    web.send(200, "text/plain", "ok");
}

// Deletes a lap of the current battery: c channel, n its number, ms its time.
int deleteLap(int c, int n, uint32_t ms) {   // an HTTP status
    size_t at = 0;
    if (c < 0 || !laps.remove(c, n, ms, &at)) return 409;
    if (!saveAll()) {
        laps.events[at].kind = battery::kLap;
        return 500;
    }
    if (c == osdChannel) postLap(c);
    return 200;
}

void webDelete() {
    int code = deleteLap(channelArg(), web.arg("n").toInt(), strtoul(web.arg("ms").c_str(), nullptr, 10));
    web.send(code, "text/plain", code == 200 ? "ok" : code == 409 ? "Lista czasów się zmieniła. Spróbuj jeszcze raz." : "Nie udało się zapisać");
}

void clearLaps() {
    laps.events.clear();
    LittleFS.remove(kFile);
    postReady();
}

void webClear() {
    clearLaps();
    web.send(200, "text/plain", "ok");
}

void webCsv() {
    web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    web.send(200, "text/csv; charset=utf-8", "kanal;bateria;okrazenie;czas_s\r\n");
    int bat[battery::kCh], lap[battery::kCh] = {};
    uint32_t carry[battery::kCh] = {};   // deleted laps: their time goes to the next one
    for (int& b : bat) b = 1;
    String part;
    for (const battery::Event& e : laps.events) {
        if (e.kind == battery::kChange) ++bat[e.ch], lap[e.ch] = 0;
        if (e.kind == battery::kMerged) {
            carry[e.ch] += e.ms;
            continue;
        }
        uint32_t ms = e.ms + carry[e.ch];
        carry[e.ch] = 0;
        if (e.kind != battery::kLap) continue;
        char l[48];   // decimal comma: opens as numbers in a Polish Excel
        snprintf(l, sizeof l, "%s;%d;%d;%lu,%02lu\r\n", battery::kNames[e.ch], bat[e.ch], ++lap[e.ch],
                 (unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 10));
        part += l;
        if (part.length() > 1000) web.sendContent(part), part = "";
    }
    if (part.length()) web.sendContent(part);
    web.sendContent("");
}

void webSend() {
    String t = web.arg("t");
    t.trim();
    bool ok = t.length() > 0 && t.length() <= kMaxText;
    for (size_t i = 0; ok && i < t.length(); ++i) ok = t[i] >= 32 && t[i] <= 126;
    if (!ok) return web.send(400, "text/plain", "1-32 znaki, bez polskich liter");
    post(t.c_str());
    web.send(200, "text/plain", "ok");
}

// ---- USB console ---------------------------------------------------------------------------
void status() {
    uint32_t ip = backpackIp;
    Serial.printf("gate-wifi  from ESP RSSI (D5, %d baud): %lu lines, last text \"%s\"\n", kBaud, (unsigned long)linesIn,
                  lastText);
    Serial.printf("quad battery %.1f V%s, telemetry packets %lu, new packs seen %lu\n", pack.volts(), pack.fresh(millis()) ? "" : " (no telemetry now)",
                  (unsigned long)telemetryPackets, (unsigned long)packsSeen);
    Serial.printf("OSD channel %s, %u events kept%s\n", battery::kNames[osdChannel], (unsigned)laps.events.size(),
                  fileOk ? "" : ", FLASH NOT WORKING");
    for (int ch = 0; ch < calib::kCh; ++ch)
        Serial.printf("gate %s: %s, level %.1f dB | wants enter %.1f exit %.1f minlap %.1f%s, %s\n",
                      battery::kNames[ch], cal.live(millis()) ? "live" : "NO DATA", cal.now[ch].level / 10.0,
                      cal.saved[ch].enter / 10.0, cal.saved[ch].exit / 10.0, cal.saved[ch].minLap / 10.0,
                      cal.isSaved[ch] ? "" : " (default, not saved)",
                      !cal.known[ch] ? "ESP RSSI has not reported" : cal.gate[ch] == cal.saved[ch] ? "ESP RSSI agrees" : "ESP RSSI DIFFERS");
    Serial.printf("Wi-Fi \"%s\" at %s, %d device(s) | backpack %s (found %lu times)\n", kSsid,
                  WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum(),
                  ip ? IPAddress(ip).toString().c_str() : "NOT FOUND", (unsigned long)timesFound);
    Serial.printf("its own network: \"%s\", fetched %lu times, %s\n", radioName, (unsigned long)fetchTries, fetchResult);
    Serial.printf("sent %lu, failed %lu, dropped %lu, waiting %u, last reply: %s\n", (unsigned long)sentOk,
                  (unsigned long)sentFail, (unsigned long)dropped, (unsigned)uxQueueMessagesWaiting(outbox), lastReply);
}

void command(String l) {
    l.trim();
    if (l.startsWith("send ")) {   // test: any text
        String t = l.substring(5);
        t.trim();
        if (t.length()) return post(t.c_str());
    }
    if (l.startsWith("line ")) return onGateLine(l.substring(5).c_str());
    if (l.startsWith("radio")) {   // the backpack's own network; without a name: none
        String n = l.substring(5);
        n.trim();
        Serial.println(setRadio(n) ? "saved" : "NOT SAVED: the name starts with \"ExpressLRS TX Backpack\"");
        return;
    }
    if (l.startsWith("gate ")) {   // as the page does: channel name, threshold dB, shortest lap s
        char name[4] = "";
        float enter = 0, minLap = 0;
        int n = sscanf(l.c_str() + 5, "%3s %f %f", name, &enter, &minLap), ch = battery::channelOf(name);
        calib::Settings s = calib::make(lroundf(enter * 10), lroundf(minLap * 10));
        if (n == 3 && ch >= 0 && calib::valid(s)) {
            Serial.println(saveSettings(ch, s) ? "saved" : "NOT SAVED");
            return;
        }
    }
    if (l.startsWith("laps ") || l.startsWith("delete ")) {   // laps R1 | delete R1 2
        char name[4] = "";
        int n = 0;
        sscanf(l.c_str() + l.indexOf(' ') + 1, "%3s %d", name, &n);
        int ch = battery::channelOf(name);
        if (ch >= 0) {
            auto all = laps.currentLaps(ch);
            if (l[0] == 'd') Serial.println(n > 0 && n <= (int)all.size() && deleteLap(ch, n, all[n - 1]) == 200 ? "deleted" : "NOT DELETED");
            for (uint32_t ms : laps.currentLaps(ch)) Serial.printf("%lu ", (unsigned long)ms);
            Serial.println("ms");
            return;
        }
    }
    if (l == "new") return (void)newBattery(osdChannel);
    if (l == "pins") return showPins();
    if (l == "clear") return clearLaps();
    if (l == "status" || l.isEmpty()) return status();
    Serial.println("status | send TEXT | line TEXT | gate R1 DB MINLAP | radio NAME | laps R1 | delete R1 N | pins | new | clear");
}

}  // namespace

void setup() {
    Serial.begin(115200);
    startUart();
    outbox = xQueueCreate(16, sizeof(Msg));
    radioLock = xSemaphoreCreateMutex();
    prefs.begin("labtimer");
    strlcpy(radioName, prefs.getString("radio", "").c_str(), sizeof radioName);
    osdChannel = constrain(prefs.getInt("channel", osdChannel), 0, battery::kCh - 1);
    loadLaps();
    loadSettings();

    // 2.4 GHz only: the backpack (ESP8285) has no 5 GHz, and ESP RSSI listens there.
    WiFi.onEvent(onIpAssigned, ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED);
    WiFi.mode(WIFI_AP);
    bool band = WiFi.setBandMode(WIFI_BAND_MODE_2G_ONLY);
    bool ap = WiFi.softAP(kSsid, kWifiPass, kChannel, 0, kMaxStations);
    Serial.printf("gate-wifi: lines on D5 (GPIO%d) %d baud, Wi-Fi \"%s\" %s%s, page http://%s\n", kRxPin, kBaud, kSsid,
                  ap ? "on" : "FAILED", band ? "" : " (2.4 GHz setting refused)", WiFi.softAPIP().toString().c_str());

    web.on("/", HTTP_GET, [] { web.send_P(200, "text/html; charset=utf-8", kPage); });
    web.on("/state", HTTP_GET, sendState);
    web.on("/send", HTTP_POST, webSend);
    web.on("/osd", HTTP_POST, webOsd);
    web.on("/radios", HTTP_GET, sendRadios);
    web.on("/radio", HTTP_POST, webRadio);
    web.on("/cal", HTTP_GET, sendCal);
    web.on("/cal", HTTP_POST, webCal);
    web.on("/measure", HTTP_POST, webMeasure);
    web.on("/battery", HTTP_POST, webBattery);
    web.on("/delete", HTTP_POST, webDelete);
    web.on("/clear", HTTP_POST, webClear);
    web.on("/laps.csv", HTTP_GET, webCsv);
    web.onNotFound([] { web.send(404, "text/plain", "404"); });
    web.begin();
    telemetry.begin(kTelemetryPort);

    xTaskCreate(senderTask, "backpack", 8192, nullptr, 1, nullptr);
}

void loop() {
    readLines();
    web.handleClient();
    readTelemetry();
    cal.tick(millis());

    // "READY" once, the first time the backpack is found.
    static bool readySent = false;
    if (!readySent && backpackIp) {
        readySent = true;
        postReady();
    }

    static String line;
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\n' || c == '\r') {
            if (line.length()) command(line);
            line = "";
        } else if (line.length() < 80) {
            line += c;
        }
    }
    delay(1);
}
