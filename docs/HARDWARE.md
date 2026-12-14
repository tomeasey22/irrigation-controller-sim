# Desk kit: running the controller on an ESP32

The same controller code as the simulator, on a real ESP32 with LEDs for the 16
zones, a small OLED screen, nine buttons and real sensors. Everything below is
also wired up in the Wokwi simulation (see [wokwi/README.md](../wokwi/README.md)),
so the firmware can be tried before buying anything.

## Parts

| Part | Job |
|---|---|
| ESP32 DevKit V1 (DOIT, 30 pins) | Runs the firmware; USB for power, flashing and the serial console |
| 0.96 inch SSD1306 OLED, 128x64, I2C | Front-panel display |
| PCA9685 16-channel board | Drives the 16 zone outputs from the I2C bus |
| 16 + 3 LEDs, 330 ohm resistors | Zone lamps (the PCA9685 board already has 220 ohm on each output), pumps and alarm |
| 9 push buttons | UP, DOWN, LEFT, RIGHT, OK, MENU, START, STOP, AUTO |
| Rain sensor module (LM393 type) | Rain hold |
| YF-S201 flow sensor | Flow reading, volumes, flow faults and leaks |
| DS1302 clock module + CR2032 cell | Keeps the time while unplugged |
| 2 x 830-hole breadboards, jumper and Dupont wires | Assembly |

## Pin map

The single source of truth is [esp32/src/board_pins.h](../esp32/src/board_pins.h).

| ESP32 pin | Connects to | Notes |
|---|---|---|
| GPIO 21, 22 | SDA, SCL of the OLED and the PCA9685 | One I2C bus; OLED at 0x3C, PCA9685 at 0x40 |
| GPIO 23 | PCA9685 OE | Held high (outputs off) until every channel is set off |
| PCA9685 outputs 0 to 15 | Zone LEDs 1 to 16, to ground | Built-in 220 ohm resistors |
| GPIO 25, 26 | Pump 1 and pump 2 LEDs | 330 ohm to each LED |
| GPIO 12 | Alarm LED | 330 ohm; the LED to ground also keeps this boot pin low at reset |
| GPIO 27 | YF-S201 signal | Through 10k in series and 20k to ground: the sensor runs on 5 V |
| GPIO 39 | Rain module DO | Module powered from 3.3 V; DO goes low when wet |
| GPIO 33 | Suspend switch to ground | Internal pull-up; closed = tank low |
| GPIO 35 | Start-input switch to ground | Needs a 10k pull-up to 3.3 V (input-only pin) |
| GPIO 15, 32, 2 | DS1302 CE, DAT, CLK | Module on 3.3 V; GPIO 2 also lights the board's blue LED |
| GPIO 13, 14, 16, 17 | UP, DOWN, LEFT, RIGHT buttons to ground | Internal pull-ups |
| GPIO 18, 19, 4, 5 | OK, MENU, START, STOP buttons to ground | Internal pull-ups |
| GPIO 36 | AUTO button to ground | Needs a 10k pull-up to 3.3 V (input-only pin) |

Power the OLED, PCA9685 (VCC, not V+), rain module and DS1302 from 3.3 V, and the
YF-S201 from 5 V (the VIN pin when on USB). Join every ground.

## Front panel (interim)

Until the full menus are ported from the browser simulator, the OLED has three
pages and the buttons have simple jobs:

| Button | Does |
|---|---|
| MENU | Next page: status, event log, board check |
| Arrows | Choose a program (shown on the bottom line) |
| START | Start the chosen program |
| STOP | Stop everything |
| OK | Clear an alarm |
| AUTO | Pause or resume automatic starts |

On the status page, the zone line shows `#` for an open zone, `+` for one
waiting (pump priming, or held by rain or the suspend input) and `.` for shut.
Everything else, including setting the clock, programs and options, is done over
the serial console with the commands in [PROTOCOL.md](PROTOCOL.md).

## Desk-kit defaults

The ESP32 build is compiled with `MWC_KIT_DEFAULTS`, which changes three factory
settings to suit one YF-S201 on a desk or a garden tap:

- K-factor 450 pulses per litre, the figure the sensor's makers quote. Calibrate it
  by timing a known volume into a jug, then set it with the flow-meter options.
- Flow test (option 29) off, so a dry desk demo does not log flow faults and stop.
  Turn it on with `OPT 29 1` for a wet test.
- Every zone's limits 0.10 to 0.50 L/s (6 to 30 L/min), a garden tap's range.

## Building and flashing

With [PlatformIO](https://platformio.org) (VS Code extension or command line):

```sh
pio run -d esp32               # compile
pio run -d esp32 -t upload     # flash over USB
pio device monitor -d esp32    # serial console at 115200 baud
```

At start-up the board prints a line such as
`{"boot":true,"pca9685":true,"storage":true,"rtc":false}`. `rtc` is false until
the clock is set once with `TIME`, for example `TIME 1 06:30` for Monday 06:30.

Every push to GitHub also compiles the firmware in CI and keeps `firmware.bin`
as a downloadable artifact of the run.

## How the board code is tested

`tests/esp32_host` runs the ESP32 sources on a PC against stand-in Arduino, I2C,
flash and display libraries and a bit-level model of the DS1302, checking the
PCA9685 register writes, inputs, flow counting, settings storage, the clock
protocol and a whole boot-press-run-stop sequence. The models follow the
datasheets, so they check the code against the documented behaviour; only the
real parts can confirm the parts themselves.
