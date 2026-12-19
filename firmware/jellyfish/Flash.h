// The end of the chip's 64 KB of flash is set aside for saved data:
//
//   0x0800E800  settings      2 pages of 2 KB
//   0x0800F800  update mode   1 page  (see UpdateMode.cpp)
//
// That leaves 58 KB for the program.
#pragma once
#include <stdint.h>

const uint32_t SETTINGS_ADDRESS = 0x0800E800;
const uint32_t SETTINGS_SIZE = 4096;
const uint32_t UPDATE_ADDRESS = 0x0800F800;
const uint32_t UPDATE_SIZE = 2048;

bool flashAreaIsFree();  // false if the program has grown into it
bool flashErase(uint32_t address, uint32_t size);  // whole pages
bool flashWrite(uint32_t address, const void *data, uint32_t size);
