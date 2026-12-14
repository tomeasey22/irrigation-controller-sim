#include <stdarg.h>
#include "Adafruit_SSD1306.h"
#include "Arduino.h"
#include "LittleFS.h"
#include "Wire.h"

HardwareSerial Serial;
TwoWire Wire;
LittleFSFS LittleFS;
bool Adafruit_SSD1306::present = true;
Adafruit_SSD1306* Adafruit_SSD1306::last = nullptr;

namespace fake {
uint32_t ms;
uint8_t mode[40], written[40], external[40];
void (*isr[40])();
int (*readHook)(uint8_t);
void (*writeHook)(uint8_t, uint8_t);
std::string serialIn, serialOut;
unsigned wdtFeeds;
void reset() {
    ms = 0;
    memset(mode, 0, sizeof mode);
    memset(written, 0, sizeof written);
    memset(external, 1, sizeof external); // pulled-up inputs idle high
    memset(isr, 0, sizeof isr);
    readHook = nullptr;
    writeHook = nullptr;
    serialIn.clear();
    serialOut.clear();
    wdtFeeds = 0;
}
}

uint32_t millis() { return fake::ms; }
void delayMicroseconds(uint32_t) {}
void pinMode(uint8_t p, uint8_t m) { fake::mode[p] = m; }
void digitalWrite(uint8_t p, uint8_t v) {
    fake::written[p] = v;
    if (fake::writeHook) fake::writeHook(p, v);
}
int digitalRead(uint8_t p) {
    if (fake::readHook) {
        int r = fake::readHook(p);
        if (r >= 0) return r;
    }
    return fake::mode[p] == OUTPUT ? fake::written[p] : fake::external[p];
}
uint16_t analogRead(uint8_t) { return 0; }
void attachInterrupt(uint8_t p, void (*f)(), int) { fake::isr[p] = f; }
void enableLoopWDT() {}
void feedLoopWDT() { fake::wdtFeeds++; }

int HardwareSerial::available() { return (int)fake::serialIn.size(); }
int HardwareSerial::read() {
    if (fake::serialIn.empty()) return -1;
    int c = (unsigned char)fake::serialIn[0];
    fake::serialIn.erase(0, 1);
    return c;
}
void HardwareSerial::println(const char* s) { fake::serialOut += s; fake::serialOut += "\n"; }
int HardwareSerial::printf(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    fake::serialOut += b;
    return n;
}

uint8_t TwoWire::endTransmission() {
    for (uint8_t a : present)
        if (a == cur.addr) {
            log.push_back(cur);
            return 0;
        }
    return 2; // address not acknowledged
}

size_t File::read(uint8_t* buf, size_t n) {
    size_t k = 0;
    while (data_ && k < n && pos_ < data_->size()) buf[k++] = (*data_)[pos_++];
    return k;
}
size_t File::write(const uint8_t* buf, size_t n) {
    if (!data_ || !canWrite_) return 0;
    for (size_t i = 0; i < n; i++, pos_++) {
        if (pos_ < data_->size()) (*data_)[pos_] = buf[i];
        else data_->push_back(buf[i]);
    }
    return n;
}
File LittleFSFS::open(const char* path, const char* mode) {
    std::string m(mode);
    if (m == "w") {
        files[path].clear();
        return File(&files[path], true);
    }
    auto it = files.find(path);
    if (it == files.end()) return File();
    return File(&it->second, m == "r+");
}
