#include "Keyframes.h"
#include <string.h>
#include "DefaultPattern.h"

Pattern pattern;
uint16_t speedPercent = 100;

static int current = 0;         // keyframe we are blending away from
static uint32_t position = 0;   // time since it, in 1/100 ms
static bool held = false;
static uint8_t heldFrame[LED_COUNT][3];

void loadDefaultPattern() {
  const int n = sizeof DEFAULT_PATTERN / sizeof DEFAULT_PATTERN[0];
  static_assert(n >= 1 && n <= MAX_KEYFRAMES, "DefaultPattern.h needs 1 to 64 keyframes");
  for (int k = 0; k < n; k++) {
    const DefaultKeyframe &from = DEFAULT_PATTERN[k];
    Keyframe &to = pattern.keys[k];
    to.ms = from.ms;
    to.blend = from.blend;
    for (int i = 0; i < LED_COUNT; i++) {
      to.rgb[i][0] = from.leds[i] >> 16;
      to.rgb[i][1] = from.leds[i] >> 8;
      to.rgb[i][2] = from.leds[i];
    }
  }
  pattern.count = n;
  brightness = DEFAULT_BRIGHTNESS;
  speedPercent = 100;
  restartPattern();
}

void restartPattern() {
  current = 0;
  position = 0;
  held = false;
}

void holdFrame(const uint8_t rgb[LED_COUNT][3]) {
  memcpy(heldFrame, rgb, sizeof heldFrame);
  held = true;
}

static uint32_t lengthOf(int k) {
  uint32_t ms = pattern.keys[k].ms;
  return (ms ? ms : 1) * 100;
}

uint32_t patternTime() {
  uint32_t time = position;
  for (int k = 0; k < current; k++) time += lengthOf(k);
  return time / 100;
}

void playKeyframes(uint32_t elapsedMs) {
  if (held) {
    for (int i = 0; i < LED_COUNT; i++) {
      setLed(i, heldFrame[i][0], heldFrame[i][1], heldFrame[i][2]);
    }
    return;
  }

  if (elapsedMs > 1000) elapsedMs = 1000;  // after a pause, don't race to catch up
  position += elapsedMs * speedPercent;
  while (position >= lengthOf(current)) {
    position -= lengthOf(current);
    current = (current + 1) % pattern.count;
  }

  const Keyframe &a = pattern.keys[current];
  const Keyframe &b = pattern.keys[(current + 1) % pattern.count];

  // How far from a to b, 0-1024.
  int32_t t = 0;
  if (a.blend != HOLD) t = (position / 100) * 1024 / (lengthOf(current) / 100);
  if (a.blend == SMOOTH) t = ((t * t) >> 10) * (3072 - 2 * t) >> 10;

  for (int i = 0; i < LED_COUNT; i++) {
    uint8_t c[3];
    for (int k = 0; k < 3; k++) {
      c[k] = a.rgb[i][k] + (((int32_t)b.rgb[i][k] - a.rgb[i][k]) * t) / 1024;
    }
    setLed(i, c[0], c[1], c[2]);
  }
}
