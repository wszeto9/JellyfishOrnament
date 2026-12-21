#include "Flash.h"
#include <Arduino.h>

extern "C" uint32_t _sidata, _sdata, _edata;  // from the linker script

bool flashAreaIsFree() {
  uint32_t programEnd = (uint32_t)&_sidata + ((uint32_t)&_edata - (uint32_t)&_sdata);
  return programEnd <= SETTINGS_ADDRESS;
}

bool flashErase(uint32_t address, uint32_t size) {
  FLASH_EraseInitTypeDef erase = {};
  erase.TypeErase = FLASH_TYPEERASE_PAGES;
  erase.Page = (address - FLASH_BASE) / FLASH_PAGE_SIZE;
  erase.NbPages = size / FLASH_PAGE_SIZE;
  uint32_t badPage;
  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);
  bool ok = HAL_FLASHEx_Erase(&erase, &badPage) == HAL_OK;
  HAL_FLASH_Lock();
  return ok;
}

bool flashWrite(uint32_t address, const void *data, uint32_t size) {
  const uint8_t *from = (const uint8_t *)data;
  bool ok = true;
  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);
  for (uint32_t i = 0; i < size && ok; i += 8) {  // flash is written 8 bytes at a time
    uint64_t chunk = ~0ULL;
    memcpy(&chunk, from + i, min(size - i, (uint32_t)8));
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, address + i, chunk) == HAL_OK;
  }
  HAL_FLASH_Lock();
  return ok;
}
