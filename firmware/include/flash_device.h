#pragma once

#include <stdint.h>
#include <stddef.h>

/* NOR flash: program may only change 1 bits to 0. Erase restores 0xFF
 * for one sector. Callers must not assume a multi-byte program is atomic.
 */
class FlashDevice {
 public:
  virtual ~FlashDevice() = default;
  virtual uint32_t size() const = 0;
  virtual uint32_t sector_size() const = 0;
  virtual bool read(uint32_t addr, uint8_t* dst, size_t len) = 0;
  virtual bool program(uint32_t addr, const uint8_t* src, size_t len) = 0;
  virtual bool erase(uint32_t addr) = 0;
};
