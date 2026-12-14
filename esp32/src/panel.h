/**
 * @file panel.h
 * @brief Front panel for the desk kit: a 128x64 OLED and nine buttons.
 *
 * This is an interim panel until the full menus are ported from the browser
 * simulator. It shows three pages (status, event log, board) and gives the
 * buttons simple jobs:
 *
 *   MENU        next page            START  start the selected program
 *   arrows      choose a program     STOP   stop everything
 *   OK          clear an alarm       AUTO   pause or resume automatic starts
 */
#pragma once
#include <stdint.h>
#include "controller.h"
#include "esp32_hal.h"

class Panel {
  public:
    Panel(Controller& c, EspHal& h) : ctl_(c), hal_(h) {}

    bool begin(); ///< false if no display answers
    void poll();  ///< read buttons; call every loop
    void draw(bool rtcOk);

  private:
    void onPress(uint8_t button);
    void flash(const char* msg);

    Controller& ctl_;
    EspHal& hal_;
    bool oledOk_ = false;
    uint8_t page_ = 0;
    uint8_t sel_ = 0; ///< selected program, 0-based
    uint16_t stable_ = 0, last_ = 0;
    uint32_t changedAt_[9] = {};
    char msg_[22] = "";
    uint32_t msgUntil_ = 0;
};
