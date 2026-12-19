/*
 * Jellyfish Ornament
 *
 * Plays a looping light pattern on 13 LEDs. The pattern is a list of
 * keyframes: each one is a colour for every LED, plus how long to take to
 * blend to the next one. Keyframes can be changed from the settings page
 * over USB (docs/index.html), so you only need to edit this code if you want
 * something keyframes can't do.
 *
 * Where to look:
 *   DefaultPattern.h  the pattern it plays out of the box
 *   loop(), below     write your own animation in code
 *   Leds.h            LED numbering and the current limit
 *   SerialLink.cpp    the USB commands
 *
 * Arduino IDE settings (STM32 core 2.12.0 or newer, Tools menu):
 *   Board              Generic STM32C0 series
 *   Board part number  Generic C071G8Ux
 *   USB support        CDC (generic 'Serial' supersede U(S)ART)
 *   Upload method      STM32CubeProgrammer (DFU)
 *
 * To upload, the ornament has to be in update mode: plug it in, unplug it
 * within a second, and plug it back in. The LEDs stay dark. See README.md.
 */
#include "Keyframes.h"
#include "Leds.h"
#include "SerialLink.h"
#include "Settings.h"
#include "UpdateMode.h"

#ifndef USBD_USE_CDC
#error "Set Tools > USB support to: CDC (generic 'Serial' supersede U(S)ART)"
#endif

void setup() {
  // Keep the USB clock locked to the computer's, so USB stays reliable as the
  // chip warms up.
  __HAL_RCC_CRS_CLK_ENABLE();
  CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN;

  Serial.begin(115200);  // the speed doesn't matter over USB
  ledsBegin();
  settingsLoad();        // the saved pattern, or DefaultPattern.h if none
}

void loop() {
  updateModeTick();      // keep this: it is how you get back into update mode
  serialTick();

  // One frame every 10 ms.
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 10) return;
  uint32_t elapsed = now - lastFrame;
  lastFrame = now;

  playKeyframes(elapsed);

  // To animate in code instead, replace playKeyframes() with your own.
  // LEDs 0-7 are the head, 8-12 run down the tail. For example, a red dot
  // moving down the tail:
  //
  //   for (int i = 0; i < LED_COUNT; i++) setLed(i, 0, 0, 0);
  //   setLed(8 + (now / 200) % 5, 255, 0, 0);

  showLeds();
}
