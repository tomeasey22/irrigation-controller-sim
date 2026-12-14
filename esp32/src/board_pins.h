/**
 * @file board_pins.h
 * @brief Pin map for the ESP32 desk kit (docs/HARDWARE.md).
 *
 * wokwi/diagram.json wires the simulated board to the same pins, so a change here
 * must be made there too.
 */
#pragma once

// ---- I2C bus: OLED and PCA9685 share it ---------------------------------------
#define PIN_I2C_SDA  21
#define PIN_I2C_SCL  22
#define OLED_ADDR    0x3C
#define PCA9685_ADDR 0x40
#define PIN_PCA_OE   23 ///< PCA9685 output enable, active low; held high until set up

// ---- outputs driven straight from the ESP32 -----------------------------------
#define PIN_PUMP1     25
#define PIN_PUMP2     26
#define PIN_ALARM_LED 12 ///< a boot-strapping pin: the LED to ground keeps it low at reset

// ---- field inputs ---------------------------------------------------------------
#define PIN_FLOW        27 ///< YF-S201 signal through a 10k / 20k divider (5 V to 3.3 V)
#define PIN_RAIN        39 ///< rain module digital output; input-only pin, module has a pull-up
#define RAIN_ACTIVE_LOW 1  ///< typical LM393 rain modules pull DO low when wet
#define PIN_SUSPEND     33 ///< switch to ground = tank low (internal pull-up)
#define PIN_START       35 ///< switch to ground = start; input-only, needs a 10k pull-up
#define PIN_WIND_POT    -1 ///< 34 if a trimmer stands in for an anemometer; -1 = none
#define WIND_MAX_KPH    80 ///< trimmer fully clockwise reads as this speed

// ---- DS1302 clock (three-wire, not I2C) -------------------------------------------
#define PIN_RTC_CE  15
#define PIN_RTC_DAT 32
#define PIN_RTC_CLK 2 ///< also the board's blue LED, which flickers when the clock is read

// ---- front-panel buttons, each to ground --------------------------------------------
#define PIN_BTN_UP    13
#define PIN_BTN_DOWN  14
#define PIN_BTN_LEFT  16
#define PIN_BTN_RIGHT 17
#define PIN_BTN_OK    18
#define PIN_BTN_MENU  19
#define PIN_BTN_START 4
#define PIN_BTN_STOP  5
#define PIN_BTN_AUTO  36 ///< input-only, needs a 10k pull-up to 3.3 V
