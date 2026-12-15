// gate-wifi: ESP B of the two-board gate. XIAO ESP32-C5, Arduino. Nothing to
// set up: it connects and forwards on its own.
//
//   ESP A (../gate-rssi) times the laps on R1 R3 R6 R7 and sends each result
//   as a text line on its D4 (115200 baud), e.g. "R3 L2 23.41 B22.90".
//   This board reads the lines on D5 (GPIO24) and posts each one, as it is,
//   to the radio's ELRS backpack over its Wi-Fi:
//     POST http://10.0.0.1/text  t=R3 L2 23.41 B22.90
//   The backpack (LabTimeOSD/backpack, branch lap-text) passes it to EdgeTX,
//   the TxtTest widget lists it. "READY" goes out once Wi-Fi is connected.
//
// Wiring: ESP A D4 -> ESP B D5, GND - GND (5V - 5V if one USB feeds both).
// USB console (115200), optional: status | send TEXT.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>

namespace {

constexpr int kRxPin = 24;   // XIAO D5
constexpr int kTxPin = 23;   // XIAO D4 (not used: nothing goes back to ESP A)
constexpr int kBaud = 115200;
const char* kSsid = "ExpressLRS TX Backpack CD0CBD";
const char* kWifiPass = "expresslrs";
const char* kHost = "10.0.0.1";

// ---- sending to the backpack (own task: a slow HTTP call never stalls the UART) ------
struct Msg {
    char text[33];   // the backpack takes at most 32 characters
};
QueueHandle_t outbox;
uint32_t linesIn = 0, sentOk = 0, sentFail = 0, dropped = 0;
char lastLine[33] = "-";
char lastReply[64] = "-";

void post(const char* text) {
    Msg m;
    strncpy(m.text, text, sizeof m.text - 1);
    m.text[sizeof m.text - 1] = 0;
    if (xQueueSend(outbox, &m, 0) != pdTRUE) ++dropped;
    Serial.printf("-> \"%s\"\n", m.text);
}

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

void senderTask(void*) {
    Msg m;
    for (;;) {
        if (xQueueReceive(outbox, &m, portMAX_DELAY) != pdTRUE) continue;
        bool ok = false;
        for (int attempt = 0; attempt < 3 && !ok; ++attempt) {
            if (WiFi.status() != WL_CONNECTED) {
                snprintf(lastReply, sizeof lastReply, "no Wi-Fi");
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            HTTPClient http;
            http.setTimeout(1500);
            http.setConnectTimeout(1500);
            if (!http.begin(String("http://") + kHost + "/text")) continue;
            http.addHeader("Content-Type", "application/x-www-form-urlencoded");
            int code = http.POST("t=" + formEncode(m.text));
            String reply = code > 0 ? http.getString() : http.errorToString(code);
            http.end();
            snprintf(lastReply, sizeof lastReply, "%d %s", code, reply.c_str());
            ok = code == 200;
            if (!ok) vTaskDelay(pdMS_TO_TICKS(300));
        }
        if (ok) ++sentOk;
        else ++sentFail;
        Serial.printf("   backpack: %s\n", lastReply);
    }
}

// ---- lines from ESP A -------------------------------------------------------------------
char rx[64];
size_t rxLen = 0;

void readLines() {
    while (Serial1.available()) {
        char c = (char)Serial1.read();
        if (c == '\n' || c == '\r') {
            if (rxLen) {
                rx[rxLen] = 0;
                ++linesIn;
                strncpy(lastLine, rx, sizeof lastLine - 1);
                post(rx);
            }
            rxLen = 0;
        } else if (c >= 32 && c <= 126 && rxLen + 1 < sizeof rx) {
            rx[rxLen++] = c;
        }
    }
}

void status() {
    Serial.printf("gate-wifi  from ESP A (D5, %d baud): %lu lines, last \"%s\"\n", kBaud, (unsigned long)linesIn,
                  lastLine);
    Serial.printf("Wi-Fi \"%s\": %s %s | backpack %s: sent %lu, failed %lu, dropped %lu, last reply: %s\n", kSsid,
                  WiFi.status() == WL_CONNECTED ? "connected" : "NOT connected",
                  WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "", kHost,
                  (unsigned long)sentOk, (unsigned long)sentFail, (unsigned long)dropped, lastReply);
}

void command(String l) {
    l.trim();
    if (l.startsWith("send ")) {   // test: any text
        String t = l.substring(5);
        t.trim();
        if (t.length()) return post(t.c_str());
    }
    if (l == "status" || l.isEmpty()) return status();
    Serial.println("status | send TEXT");
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial1.setRxBufferSize(1024);
    Serial1.begin(kBaud, SERIAL_8N1, kRxPin, kTxPin);

    outbox = xQueueCreate(16, sizeof(Msg));
    xTaskCreate(senderTask, "backpack", 6144, nullptr, 1, nullptr);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(kSsid, kWifiPass);
    Serial.printf("gate-wifi: lines on D5 (GPIO%d) %d baud, Wi-Fi \"%s\", backpack %s\n", kRxPin, kBaud, kSsid, kHost);
}

void loop() {
    readLines();

    // "READY" once, the first time the backpack's Wi-Fi is up.
    static bool readySent = false;
    if (!readySent && WiFi.status() == WL_CONNECTED) {
        readySent = true;
        Serial.printf("Wi-Fi connected, %s\n", WiFi.localIP().toString().c_str());
        post("READY");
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
