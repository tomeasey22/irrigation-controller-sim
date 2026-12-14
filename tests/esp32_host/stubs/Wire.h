#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

struct I2cWrite {
    uint8_t addr;
    std::vector<uint8_t> bytes;
};

class TwoWire {
  public:
    void begin(int, int) {}
    void setClock(uint32_t) {}
    void beginTransmission(uint8_t a) { cur.addr = a; cur.bytes.clear(); }
    size_t write(uint8_t b) { cur.bytes.push_back(b); return 1; }
    size_t write(const uint8_t* d, size_t n) { cur.bytes.insert(cur.bytes.end(), d, d + n); return n; }
    uint8_t endTransmission();
    std::vector<I2cWrite> log;    ///< every completed write, for tests to inspect
    std::vector<uint8_t> present; ///< addresses that acknowledge
  private:
    I2cWrite cur;
};
extern TwoWire Wire;
