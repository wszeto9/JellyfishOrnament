#include "Leds.h"
#include <Arduino.h>

// In sk6812.S. Runs from RAM so its timing is exact.
extern "C" __attribute__((long_call))
void sk_send(const uint8_t *buf, uint32_t len, uint32_t pinmask, uint32_t gpio_base);

#define HEAD_PIN PB8
#define TAIL_PIN PA2

uint8_t brightness = 48;

static uint8_t color[LED_COUNT][3];  // what setLed() was given: red, green, blue
static uint8_t wire[LED_COUNT][3];   // what is sent: green, red, blue

/*
 * The tail LEDs are not all the same part. The last one (U17, SK6805-EC14)
 * gives about a tenth of the light of the others, so U16 is turned down to
 * halfway between its neighbours to make the tip taper smoothly.
 * Measured: see firmware/led_test/cal/README.md. 255 = unchanged.
 */
static const uint8_t U16_TRIM[3] = { 169, 176, 166 };
static const int U16 = 11;

void ledsBegin() {
  pinMode(HEAD_PIN, OUTPUT);
  pinMode(TAIL_PIN, OUTPUT);
  digitalWrite(HEAD_PIN, LOW);
  digitalWrite(TAIL_PIN, LOW);
}

void setLed(int i, uint8_t red, uint8_t green, uint8_t blue) {
  if (i < 0 || i >= LED_COUNT) return;
  color[i][0] = red;
  color[i][1] = green;
  color[i][2] = blue;
}

void showLeds() {
  // Full brightness is about 15 mA per colour per LED.
  uint32_t total = 0;
  for (int i = 0; i < LED_COUNT; i++) {
    for (int c = 0; c < 3; c++) total += color[i][c];
  }
  uint32_t level = brightness;
  uint32_t milliamps = total * level / 255 * 15 / 255;
  if (milliamps > MAX_MILLIAMPS) level = level * MAX_MILLIAMPS / milliamps;

  static const uint8_t GRB[3] = { 1, 0, 2 };
  for (int i = 0; i < LED_COUNT; i++) {
    for (int k = 0; k < 3; k++) {
      int c = GRB[k];
      uint32_t trim = (i == U16) ? U16_TRIM[c] : 255;
      wire[i][k] = (color[i][c] * level * trim + 32512) / 65025;
    }
  }

  // Interrupts off while sending: 0.25 ms for the head, 0.15 ms for the tail.
  noInterrupts();
  sk_send(wire[0], HEAD_COUNT * 3, digitalPinToBitMask(HEAD_PIN),
          (uint32_t)digitalPinToPort(HEAD_PIN));
  interrupts();
  noInterrupts();
  sk_send(wire[HEAD_COUNT], TAIL_COUNT * 3, digitalPinToBitMask(TAIL_PIN),
          (uint32_t)digitalPinToPort(TAIL_PIN));
  interrupts();
}
