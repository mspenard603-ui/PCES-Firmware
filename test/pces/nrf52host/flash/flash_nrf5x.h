// Host stand-in for the Adafruit core's internal-flash driver, for test/pces/test_pcesota_nrf52store.cpp.
// The test maps the nRF52 flash range at its real addresses, so a write is a plain copy; like the
// real driver's page cache, nothing is lost across the store's "reboot" because flash itself persists.
#pragma once
#include <stdint.h>
#include <string.h>

inline int flash_nrf5x_write(uint32_t dst, const void* src, uint32_t len) {
  memcpy((void*)(uintptr_t)dst, src, len);
  return (int)len;
}

inline void flash_nrf5x_flush() {
}
