// Keyframe patterns: what they are, and playing them.
#pragma once
#include <stdint.h>
#include "Leds.h"

const int MAX_KEYFRAMES = 64;

enum Blend : uint8_t {
  LINEAR = 0,  // steady blend to the next keyframe
  SMOOTH = 1,  // blend that starts and ends gently
  HOLD = 2,    // no blend: stay on this colour, then jump
};

struct Keyframe {
  uint16_t ms;                 // time from this keyframe to the next
  uint8_t blend;
  uint8_t rgb[LED_COUNT][3];
};

struct Pattern {
  int count;                   // keyframes in use; after the last, back to the first
  Keyframe keys[MAX_KEYFRAMES];
};

extern Pattern pattern;        // the one that is playing
extern uint16_t speedPercent;  // 100 = as designed

void loadDefaultPattern();
void restartPattern();
uint32_t patternTime();        // how far into the loop we are, in ms
void playKeyframes(uint32_t elapsedMs);  // move on, and set the LEDs

// Freeze on one frame (the settings page uses this while editing).
void holdFrame(const uint8_t rgb[LED_COUNT][3]);
