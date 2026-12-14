// Wokwi custom chip: a model of the NXP PCA9685 16-channel LED driver, enough to
// test the firmware's use of it. Registers follow the datasheet (section 7.3):
// MODE1/MODE2, four registers per channel from 0x06, ALL_LED from 0xFA, register
// auto-increment, sleep, and the active-low OE pin. PWM duty is not simulated: a
// channel with any on-time shows as on, which is all the firmware uses.
#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODE1 0x00
#define LED0 0x06
#define ALL_LED 0xFA
#define MODE1_SLEEP 0x10
#define MODE1_AI 0x20
#define FULL 0x10

typedef struct {
  pin_t led[16];
  pin_t oe;
  uint8_t reg[256];
  uint8_t ptr;
  bool expect_ptr;
} chip_t;

static bool channel_on(chip_t *c, int ch) {
  const uint8_t *r = &c->reg[LED0 + 4 * ch];
  if (r[3] & FULL) return false;  // full off wins
  if (r[1] & FULL) return true;
  uint16_t on = ((r[1] & 0x0F) << 8) | r[0], off = ((r[3] & 0x0F) << 8) | r[2];
  return on != off;
}

static void refresh(chip_t *c) {
  bool enabled = pin_read(c->oe) == LOW && !(c->reg[MODE1] & MODE1_SLEEP);
  for (int ch = 0; ch < 16; ch++) pin_write(c->led[ch], enabled && channel_on(c, ch) ? HIGH : LOW);
}

static void store(chip_t *c, uint8_t r, uint8_t v) {
  c->reg[r] = v;
  if (r >= ALL_LED && r <= ALL_LED + 3)
    for (int ch = 0; ch < 16; ch++) c->reg[LED0 + 4 * ch + (r - ALL_LED)] = v;
}

static bool on_connect(void *user, uint32_t address, bool read) {
  chip_t *c = user;
  c->expect_ptr = !read;  // a write starts with the register pointer
  return true;
}

static bool on_write(void *user, uint8_t data) {
  chip_t *c = user;
  if (c->expect_ptr) {
    c->ptr = data;
    c->expect_ptr = false;
  } else {
    store(c, c->ptr, data);
    if (c->reg[MODE1] & MODE1_AI) c->ptr++;
    refresh(c);
  }
  return true;
}

static uint8_t on_read(void *user) {
  chip_t *c = user;
  uint8_t v = c->reg[c->ptr];
  if (c->reg[MODE1] & MODE1_AI) c->ptr++;
  return v;
}

static void on_disconnect(void *user) {}

static void on_oe(void *user, pin_t pin, uint32_t value) { refresh(user); }

void chip_init(void) {
  chip_t *c = malloc(sizeof(chip_t));
  memset(c, 0, sizeof *c);
  c->reg[MODE1] = 0x11;  // power-on: asleep, ALLCALL
  c->reg[0x01] = 0x04;
  for (int ch = 0; ch < 16; ch++) c->reg[LED0 + 4 * ch + 3] = FULL;  // all channels off
  char name[8];
  for (int ch = 0; ch < 16; ch++) {
    snprintf(name, sizeof name, "LED%d", ch);
    c->led[ch] = pin_init(name, OUTPUT_LOW);
  }
  c->oe = pin_init("OE", INPUT_PULLUP);  // the breakout pulls OE low; here it floats high until driven
  pin_watch_config_t watch = { .user_data = c, .edge = BOTH, .pin_change = on_oe };
  pin_watch(c->oe, &watch);
  i2c_config_t i2c = {
    .user_data = c,
    .address = 0x40,
    .scl = pin_init("SCL", INPUT),
    .sda = pin_init("SDA", INPUT),
    .connect = on_connect,
    .read = on_read,
    .write = on_write,
    .disconnect = on_disconnect,
  };
  i2c_init(&i2c);
}
