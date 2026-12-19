#include "SerialLink.h"
#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#include "Keyframes.h"
#include "Settings.h"
#include "UpdateMode.h"

// New keyframes collect here and only start playing on END, so a pattern that
// is cut off halfway never shows.
static Pattern incoming;
static int expected = 0;

static void ok() { Serial.println("OK"); }

static void error(const char *why) {
  Serial.print("ERR ");
  Serial.println(why);
}

static void report(const char *problem) {
  if (problem) error(problem);
  else ok();
}

// Reads the next word as a whole number. False if it is missing or out of range.
static bool number(long low, long high, long &value) {
  const char *word = strtok(nullptr, " ");
  if (!word) return false;
  char *end;
  value = strtol(word, &end, 10);
  return *end == '\0' && value >= low && value <= high;
}

static int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Reads the next word as 13 colours, RRGGBB each, with nothing in between.
static bool colors(uint8_t rgb[LED_COUNT][3]) {
  const char *word = strtok(nullptr, " ");
  if (!word || strlen(word) != LED_COUNT * 6) return false;
  for (int i = 0; i < LED_COUNT * 3; i++) {
    int high = hexDigit(word[i * 2]), low = hexDigit(word[i * 2 + 1]);
    if (high < 0 || low < 0) return false;
    rgb[i / 3][i % 3] = high * 16 + low;
  }
  return true;
}

static void sendInfo() {
  Serial.print("OK jellyfish 1 leds=");
  Serial.print(LED_COUNT);
  Serial.print(" max=");
  Serial.print(MAX_KEYFRAMES);
  Serial.print(" keys=");
  Serial.print(pattern.count);
  Serial.print(" bright=");
  Serial.print(brightness);
  Serial.print(" speed=");
  Serial.print(speedPercent);
  Serial.print(" saved=");
  Serial.println(settingsAreSaved() ? 1 : 0);
}

static void sendPattern() {
  static const char HEX_DIGITS[] = "0123456789abcdef";
  for (int k = 0; k < pattern.count; k++) {
    const Keyframe &key = pattern.keys[k];
    char hex[LED_COUNT * 6 + 1];
    char *p = hex;
    for (int i = 0; i < LED_COUNT * 3; i++) {
      uint8_t v = key.rgb[i / 3][i % 3];
      *p++ = HEX_DIGITS[v >> 4];
      *p++ = HEX_DIGITS[v & 15];
    }
    *p = '\0';
    Serial.print("K ");
    Serial.print(key.ms);
    Serial.print(' ');
    Serial.print(key.blend);
    Serial.print(' ');
    Serial.println(hex);
  }
  ok();
}

static void handle(char *line) {
  const char *command = strtok(line, " ");
  long a, b;
  if (!command) return;

  if (!strcmp(command, "INFO")) {
    sendInfo();

  } else if (!strcmp(command, "GET")) {
    sendPattern();

  } else if (!strcmp(command, "BEGIN")) {
    expected = 0;
    if (!number(1, MAX_KEYFRAMES, a)) return error("BEGIN needs a count from 1 to 64");
    expected = a;
    incoming.count = 0;
    ok();

  } else if (!strcmp(command, "K")) {
    if (incoming.count >= expected) return error("more keyframes than BEGIN said");
    Keyframe &key = incoming.keys[incoming.count];
    if (!number(1, 65535, a) || !number(LINEAR, HOLD, b) || !colors(key.rgb)) {
      return error("K needs ms, blend (0-2) and 13 colours");
    }
    key.ms = a;
    key.blend = b;
    incoming.count++;
    ok();

  } else if (!strcmp(command, "END")) {
    if (expected == 0 || incoming.count != expected) return error("keyframes are missing");
    pattern = incoming;
    expected = 0;
    restartPattern();
    ok();

  } else if (!strcmp(command, "SHOW")) {
    uint8_t rgb[LED_COUNT][3];
    if (!colors(rgb)) return error("SHOW needs 13 colours");
    holdFrame(rgb);
    ok();

  } else if (!strcmp(command, "PLAY")) {
    restartPattern();
    ok();

  } else if (!strcmp(command, "TIME")) {
    Serial.print("OK ");
    Serial.println((long)patternTime());

  } else if (!strcmp(command, "BRIGHT")) {
    if (!number(0, 255, a)) return error("BRIGHT needs 0 to 255");
    brightness = a;
    ok();

  } else if (!strcmp(command, "SPEED")) {
    if (!number(10, 400, a)) return error("SPEED needs 10 to 400");
    speedPercent = a;
    ok();

  } else if (!strcmp(command, "SAVE")) {
    report(settingsSave());

  } else if (!strcmp(command, "RESET")) {
    const char *problem = settingsErase();
    loadDefaultPattern();
    report(problem);

  } else if (!strcmp(command, "DFU")) {
    ok();
    Serial.flush();
    delay(50);
    enterUpdateMode();

  } else {
    error("unknown command");
  }
}

void serialTick() {
  static char line[128];
  static unsigned length = 0;
  static bool tooLong = false;

  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[length] = '\0';
      if (tooLong) error("line too long");
      else handle(line);
      length = 0;
      tooLong = false;
    } else if (length < sizeof line - 1) {
      line[length++] = c;
    } else {
      tooLong = true;
    }
  }
}
