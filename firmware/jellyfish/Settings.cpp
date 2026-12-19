#include "Settings.h"
#include <string.h>
#include "Flash.h"
#include "Keyframes.h"

/*
 * Layout: this header, then `count` keyframes, in the two flash pages before
 * the last one. The header is written last, so if the power goes during a
 * save the header is missing and the default pattern plays.
 */
struct Header {
  uint32_t magic;
  uint32_t crc;       // of everything after this field, and the keyframes
  uint16_t count;
  uint16_t speed;
  uint8_t brightness;
  uint8_t unused[3];
};
static_assert(sizeof(Header) == 16, "must stay a multiple of 8 for flash writes");
static_assert(sizeof(Header) + sizeof(Pattern::keys) <= SETTINGS_SIZE, "too big for the settings area");

const uint32_t MAGIC = 0x314C4C4A;  // "JLL1": change it if Header or Keyframe changes

static uint32_t crc32(uint32_t crc, const void *data, uint32_t size) {
  const uint8_t *p = (const uint8_t *)data;
  crc = ~crc;
  while (size--) {
    crc ^= *p++;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
  }
  return ~crc;
}

static uint32_t checksum(const Header &h, const void *keys) {
  uint32_t crc = crc32(0, &h.count, sizeof h - 8);
  return crc32(crc, keys, h.count * sizeof(Keyframe));
}

static const Header *saved() {
  const Header *h = (const Header *)SETTINGS_ADDRESS;
  if (h->magic != MAGIC || h->count < 1 || h->count > MAX_KEYFRAMES) return nullptr;
  return checksum(*h, h + 1) == h->crc ? h : nullptr;
}

bool settingsAreSaved() { return saved() != nullptr; }

void settingsLoad() {
  const Header *h = saved();
  if (!h) {
    loadDefaultPattern();
    return;
  }
  memcpy(pattern.keys, h + 1, h->count * sizeof(Keyframe));
  pattern.count = h->count;
  brightness = h->brightness;
  speedPercent = h->speed;
  restartPattern();
}

const char *settingsSave() {
  if (!flashAreaIsFree()) return "the program is too big to leave room for settings";
  Header h = {};
  h.magic = MAGIC;
  h.count = pattern.count;
  h.speed = speedPercent;
  h.brightness = brightness;
  h.crc = checksum(h, pattern.keys);

  bool ok = flashErase(SETTINGS_ADDRESS, SETTINGS_SIZE) &&
            flashWrite(SETTINGS_ADDRESS + sizeof h, pattern.keys, h.count * sizeof(Keyframe)) &&
            flashWrite(SETTINGS_ADDRESS, &h, sizeof h);
  return ok && saved() ? nullptr : "writing to flash failed";
}

const char *settingsErase() {
  if (!flashAreaIsFree()) return "the program is too big to leave room for settings";
  return flashErase(SETTINGS_ADDRESS, SETTINGS_SIZE) ? nullptr : "erasing flash failed";
}
