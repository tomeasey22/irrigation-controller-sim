// Wokwi custom chip: a paddle-wheel flow sensor like the YF-S201. Its makers quote
// a pulse rate of about 7.5 Hz per litre a minute (450 pulses per litre), which is
// the firmware's default K-factor for the desk kit. Drag the chip's flow slider
// while the simulation runs.
#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#define HZ_PER_LPM 7.5f
#define IDLE_POLL_US 100000

typedef struct {
  pin_t out;
  uint32_t flow_attr;
  timer_t timer;
  bool level;
} chip_t;

static void on_timer(void *user) {
  chip_t *c = user;
  float lpm = attr_read_float(c->flow_attr);
  if (lpm <= 0.0f) {
    c->level = true;  // idle high, as the sensor's pull-up leaves it
    pin_write(c->out, HIGH);
    timer_start(c->timer, IDLE_POLL_US, false);
    return;
  }
  c->level = !c->level;  // one full high-low cycle per pulse
  pin_write(c->out, c->level ? HIGH : LOW);
  uint32_t half_us = (uint32_t)(500000.0f / (lpm * HZ_PER_LPM));
  timer_start(c->timer, half_us ? half_us : 1, false);
}

void chip_init(void) {
  chip_t *c = malloc(sizeof(chip_t));
  c->out = pin_init("OUT", OUTPUT_HIGH);
  c->flow_attr = attr_init_float("flow", 0.0f);
  c->level = true;
  timer_config_t cfg = { .user_data = c, .callback = on_timer };
  c->timer = timer_init(&cfg);
  timer_start(c->timer, IDLE_POLL_US, false);
}
