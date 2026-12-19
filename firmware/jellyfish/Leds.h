// The 13 LEDs.
//
//   0-7   head: U5 U6 U7 U8 U9 U10 around the rim, then U11 U12 at the bottom
//   8-12  tail: U13 at the top to U17 at the tip
#pragma once
#include <stdint.h>

const int HEAD_COUNT = 8;
const int TAIL_COUNT = 5;
const int LED_COUNT = HEAD_COUNT + TAIL_COUNT;

// Most current the LEDs may draw, in mA. A frame that would need more is
// dimmed to fit. They run straight from USB, and a basic port gives 500 mA.
const uint32_t MAX_MILLIAMPS = 400;

extern uint8_t brightness;  // 0-255, applied to everything

void ledsBegin();
void setLed(int i, uint8_t red, uint8_t green, uint8_t blue);
void showLeds();            // nothing changes on the board until this is called
