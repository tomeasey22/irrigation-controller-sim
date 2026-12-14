#pragma once
#include <string>
#include <vector>
#include "Wire.h"
#define SSD1306_SWITCHCAPVCC 0x02
#define SSD1306_WHITE 1

/// Records what would be drawn, one string per text line, for tests to read.
class Adafruit_SSD1306 {
  public:
    Adafruit_SSD1306(int, int, TwoWire*, int) { last = this; }
    bool begin(int, uint8_t) { return present; }
    void setTextColor(int) {}
    void setTextSize(int) {}
    void cp437(bool) {}
    void clearDisplay() { lines.assign(1, ""); }
    void setCursor(int, int y) { while ((int)lines.size() <= y / 8) lines.push_back(""); row = y / 8; }
    void print(const char* s) { lines[row] += s; }
    void println(const char* s) { print(s); row++; if ((int)lines.size() <= row) lines.push_back(""); }
    void display() { shown = lines; }
    std::vector<std::string> lines, shown;
    int row = 0;
    static bool present;
    static Adafruit_SSD1306* last; ///< the panel's display, for tests
};
