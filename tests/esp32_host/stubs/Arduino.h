// Host stand-in for the Arduino-ESP32 API: just enough for the ESP32 sources to
// compile and run in tests. Pin levels and time are under the test's control.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define FALLING 0x02
#define IRAM_ATTR
// The real macro defines getArduinoLoopTaskStackSize(); the host has no loop task.
#define SET_LOOP_TASK_STACK_SIZE(sz) static_assert((sz) > 0, "stack size")

uint32_t millis();
void delayMicroseconds(uint32_t us);
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
uint16_t analogRead(uint8_t pin);
inline uint8_t digitalPinToInterrupt(uint8_t p) { return p; }
void attachInterrupt(uint8_t pin, void (*isr)(), int mode);
void enableLoopWDT();
void feedLoopWDT();

class HardwareSerial {
  public:
    void begin(unsigned long) {}
    int available();
    int read();
    void println(const char* s);
    int printf(const char* fmt, ...);
};
extern HardwareSerial Serial;

// ---- test controls (stubs.cpp) ----
namespace fake {
extern uint32_t ms;
extern uint8_t mode[40];
extern uint8_t written[40];  ///< level last written by the firmware
extern uint8_t external[40]; ///< level the outside world drives (buttons, sensors)
extern void (*isr[40])();
extern int (*readHook)(uint8_t pin);           ///< overrides digitalRead when it returns >= 0
extern void (*writeHook)(uint8_t pin, uint8_t v);
extern std::string serialIn, serialOut;
extern unsigned wdtFeeds;
void reset();
}
