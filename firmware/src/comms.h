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

class Comms {
  public:
    explicit Comms(Controller& c) : ctl_(c) {}

    /// Handles one line and writes one JSON reply into out (always zero-terminated).
    /// Returns false for an unknown or malformed command.
    bool handleLine(const char* line, char* out, size_t outLen);

  private:
    void status(char* out, size_t len);
    void program(uint8_t p, char* out, size_t len);
    void eventLog(uint8_t n, char* out, size_t len);
    Controller& ctl_;
};

/// "Mon 06:01:12"
void formatTime(const Clock& c, char* out, size_t len);
