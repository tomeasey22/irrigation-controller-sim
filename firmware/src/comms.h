/**
 * @file comms.h
 * @brief Line-based command protocol for the serial or Ethernet port.
 *
 * One command per line in, one single-line JSON reply out. The keypad, a PC and
 * the web app all end up calling the same Controller methods, so there is one
 * place where each action is implemented. See docs/PROTOCOL.md.
 */
#pragma once
#include <stddef.h>
#include "controller.h"

/// Reply buffers should be at least this big; longer replies are truncated safely.
#define COMMS_REPLY_SIZE 1536

class Comms {
  public:
    explicit Comms(Controller& c) : ctl_(c) {}

    /// Handles one line and writes one JSON reply into out (always zero-terminated).
    /// Returns false for an unknown or malformed command.
    bool handleLine(const char* line, char* out, size_t outLen);

  private:
    void status(char* out, size_t len);
    void program(uint8_t p, char* out, size_t len);
    void zone(uint8_t z, char* out, size_t len);
    void option(uint8_t n, char* out, size_t len);
    void options(char* out, size_t len);
    void events(bool faults, uint8_t n, char* out, size_t len);
    void zoneLog(uint8_t n, char* out, size_t len);
    Controller& ctl_;
};

/// "Mon 06:01:12"
void formatTime(const Clock& c, char* out, size_t len);

/// Millilitres per second as litres per second with two decimals, e.g. 1340 -> "1.34".
void formatLps(uint32_t mls, char* out, size_t len);
