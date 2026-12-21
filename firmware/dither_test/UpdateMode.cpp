#include "UpdateMode.h"
#include <Arduino.h>
#include "Flash.h"

/*
 * The last flash page is a log of 8-byte marks. Shortly after power-up we add
 * ARMED, and a second later CLEAR. If the last mark at power-up is ARMED, the
 * previous run was cut off inside that second, so we start the bootloader.
 * The page is only erased once it is full, every 128 power-ups.
 */
const uint32_t SLOTS = UPDATE_SIZE / 8;
const uint64_t EMPTY = ~0ULL;
const uint64_t ARMED = 0x444D5241444D5241ULL;
const uint64_t CLEAR = 0;

const uint32_t ARM_AT_MS = 100;  // ignores a plug that bounces while going in
const uint32_t CLEAR_AT_MS = 1100;

const uint32_t BOOTLOADER = 0x1FFF0000;

static const uint64_t *const slots = (const uint64_t *)UPDATE_ADDRESS;

static uint32_t firstEmpty() {
  uint32_t i = 0;
  while (i < SLOTS && slots[i] != EMPTY) i++;
  return i;
}

static void addMark(uint64_t mark) {
  uint32_t i = firstEmpty();
  if (i == SLOTS) {
    flashErase(UPDATE_ADDRESS, UPDATE_SIZE);
    i = 0;
  }
  flashWrite(UPDATE_ADDRESS + i * 8, &mark, 8);
}

void updateModeTick() {
  static uint8_t step = 0;
  if (step == 0 && millis() >= ARM_AT_MS) {
    if (flashAreaIsFree()) addMark(ARMED);
    step = 1;
  } else if (step == 1 && millis() >= CLEAR_AT_MS) {
    if (flashAreaIsFree()) addMark(CLEAR);
    step = 2;
  }
}

void enterUpdateMode() {
  if (!flashAreaIsFree()) return;
  addMark(ARMED);
  USB->BCDR &= ~USB_BCDR_DPPU;  // tell the computer we have unplugged
  delay(200);
  NVIC_SystemReset();
}

// Runs right after reset, before Arduino sets up clocks or USB, because the
// bootloader expects the chip to be untouched.
static void checkForUpdateMode() {
  // The bootloader starts a freshly uploaded program without a reset, leaving
  // its USB setup behind. Reset once so the program starts clean.
  if (RCC->APBENR1 & RCC_APBENR1_USBEN) NVIC_SystemReset();

  uint32_t i = firstEmpty();
  if (i == 0 || slots[i - 1] != ARMED) return;
  addMark(CLEAR);  // so the next power-up is normal

  uint32_t stack = ((const uint32_t *)BOOTLOADER)[0];
  uint32_t entry = ((const uint32_t *)BOOTLOADER)[1];
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_SYSCFG_REMAPMEMORY_SYSTEMFLASH();
  SCB->VTOR = BOOTLOADER;
  __asm volatile("msr msp, %0\n\tbx %1" : : "r"(stack), "r"(entry) : "memory");
  while (true) { }
}
__attribute__((section(".preinit_array"), used))
static void (*const runFirst)() = checkForUpdateMode;
