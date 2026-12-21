/*
 * Test: can low brightness be made by switching the LEDs between off and a
 * minimum level, fast (500-1000 Hz), without beating against the LEDs' own
 * internal PWM?
 *
 * Throwaway. Build with USB support OFF (Tools > USB support: None), so USB
 * interrupts never disturb the timing. sk6812.S, Flash.* and UpdateMode.* are
 * copies from ../jellyfish.
 *
 * All 13 LEDs show the same grey. After 5 s dark, each step in SEGMENTS
 * blinks its number, runs for 8 s, and at the end the board goes dark for 3 s
 * and enters update mode by itself, so the normal firmware can be flashed back
 * without replugging.
 *
 * Results, 2026-12-20 (by eye; the webcam's exposure hides this flicker):
 *   regular on/off of level 8 at 2 kHz frames flickers: 1/2 (1 kHz) a little,
 *   1/3 (667 Hz) a lot, 1/4 (500 Hz) some, 1/6 (333 Hz) a lot. Plain levels 2
 *   and 4, and level 8 resent at 2 kHz, are steady. Brightness is as expected
 *   (1/2 of 8 = level 4). Likely a beat with the LEDs' own PWM.
 *   Random on/off timing flickers too, whether all LEDs switch together or
 *   each draws its own: 1/2, 1/3 and 1/6 all flickered; plain level 3 didn't.
 *   So switching between 0 and a minimum level is not usable with these LEDs.
 */
#include "Flash.h"
#include "UpdateMode.h"

#ifdef USBD_USE_CDC
#error "Set Tools > USB support to: None"
#endif

extern "C" __attribute__((long_call))
void sk_send(const uint8_t *buf, uint32_t len, uint32_t pinmask, uint32_t gpio_base);

#define HEAD_PIN PB8
#define TAIL_PIN PA2
const int HEAD = 8, TAIL = 5;

// REGULAR: on for onFrames of every ofFrames frames, all LEDs together.
// RANDOM:  each frame is on with chance onFrames/ofFrames, all LEDs together.
// EACH:    like RANDOM, but every LED draws its own chance.
enum Timing : uint8_t { REGULAR, RANDOM, EACH };
struct Segment { uint8_t level; uint16_t periodUs; uint8_t onFrames, ofFrames; Timing timing; };
static const Segment SEGMENTS[] = {
  { 8,   500, 1, 2, REGULAR },   // 1: was "a little"
  { 8,   500, 1, 3, REGULAR },   // 2: was "a lot"
  { 8,   500, 1, 2, RANDOM },    // 3
  { 8,   500, 1, 3, RANDOM },    // 4
  { 8,   500, 1, 6, RANDOM },    // 5
  { 8,   500, 1, 3, EACH },      // 6
  { 8,   500, 1, 6, EACH },      // 7
  { 3, 10000, 1, 1, REGULAR },   // 8: plain level 3, about as bright as 2, 4 and 6
};

static uint32_t rng = 0x12345678;
static uint32_t nextRandom() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
const int SEGMENT_COUNT = sizeof SEGMENTS / sizeof SEGMENTS[0];
const uint32_t LEAD_MS = 5000, SEGMENT_MS = 8000, TAIL_MS = 3000;
// Before step k: 1 s dark, k blinks (250 ms on, 250 ms off), 750 ms dark.
const uint32_t GAP_MS = 1000, BLINK_MS = 250, SETTLE_MS = 750;
const uint8_t BLINK_LEVEL = 24;
static uint32_t introMs(int k) { return GAP_MS + (k + 1) * 2 * BLINK_MS + SETTLE_MS; }

static uint8_t buf[(HEAD + TAIL) * 3];
static void sendBuf() {
  noInterrupts();
  sk_send(buf, HEAD * 3, digitalPinToBitMask(HEAD_PIN), (uint32_t)digitalPinToPort(HEAD_PIN));
  sk_send(buf + HEAD * 3, TAIL * 3, digitalPinToBitMask(TAIL_PIN), (uint32_t)digitalPinToPort(TAIL_PIN));
  interrupts();
}

static void send(uint8_t level) {
  for (unsigned i = 0; i < sizeof buf; i++) buf[i] = level;
  noInterrupts();
  sk_send(buf, HEAD * 3, digitalPinToBitMask(HEAD_PIN), (uint32_t)digitalPinToPort(HEAD_PIN));
  sk_send(buf, TAIL * 3, digitalPinToBitMask(TAIL_PIN), (uint32_t)digitalPinToPort(TAIL_PIN));
  interrupts();
}

void setup() {
  pinMode(HEAD_PIN, OUTPUT);
  pinMode(TAIL_PIN, OUTPUT);
  digitalWrite(HEAD_PIN, LOW);
  digitalWrite(TAIL_PIN, LOW);
  send(0);
}

void loop() {
  updateModeTick();
  static uint32_t lastUs = micros(), frame = 0;
  uint32_t ms = millis();

  if (ms < LEAD_MS) return;
  uint32_t into = ms - LEAD_MS;
  int s = 0;
  while (s < SEGMENT_COUNT && into >= introMs(s) + SEGMENT_MS) into -= introMs(s++) + SEGMENT_MS;
  if (s >= SEGMENT_COUNT) {
    send(0);
    if (into >= TAIL_MS) enterUpdateMode();
    return;
  }
  if (into < introMs(s)) {                       // the step number, in blinks
    static uint32_t lastIntro = 0;
    if (ms - lastIntro < 10) return;
    lastIntro = ms;
    bool on = into >= GAP_MS && into < GAP_MS + (s + 1) * 2 * BLINK_MS && (into - GAP_MS) / BLINK_MS % 2 == 0;
    send(on ? BLINK_LEVEL : 0);
    return;
  }

  const Segment &seg = SEGMENTS[s];
  uint32_t now = micros();
  if (now - lastUs < seg.periodUs) return;
  lastUs += seg.periodUs;
  if (now - lastUs > seg.periodUs) lastUs = now;   // fell behind: don't race
  if (seg.timing == REGULAR) send(frame % seg.ofFrames < seg.onFrames ? seg.level : 0);
  else if (seg.timing == RANDOM) send(nextRandom() % seg.ofFrames < seg.onFrames ? seg.level : 0);
  else {
    for (int i = 0; i < HEAD + TAIL; i++) {
      uint8_t v = nextRandom() % seg.ofFrames < seg.onFrames ? seg.level : 0;
      buf[i * 3] = buf[i * 3 + 1] = buf[i * 3 + 2] = v;
    }
    sendBuf();
  }
  frame++;
}
