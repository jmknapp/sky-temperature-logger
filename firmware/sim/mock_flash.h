#pragma once

#include "flash_device.h"

#include <cstring>
#include <new>

/* Host-only NOR stand-in. arm_tear(n) makes the next program() store n bytes
 * and then fail. Later programs run normally.
 */
class MockFlash : public FlashDevice {
 public:
  MockFlash(uint32_t sector_size, uint32_t bytes)
      : sector_(sector_size), size_(bytes), tear_(-1), mem_(new uint8_t[bytes]) {
    memset(mem_, 0xFF, bytes);
  }

  ~MockFlash() override { delete[] mem_; }

  uint32_t size() const override { return size_; }
  uint32_t sector_size() const override { return sector_; }
  uint8_t* bytes() { return mem_; }

  void arm_tear(int nbytes) { tear_ = nbytes; }

  bool read(uint32_t addr, uint8_t* dst, size_t len) override {
    if (addr + len > size_) return false;
    memcpy(dst, mem_ + addr, len);
    return true;
  }

  bool program(uint32_t addr, const uint8_t* src, size_t len) override {
    if (addr + len > size_) return false;
    for (size_t i = 0; i < len; ++i) {
      if (tear_ == 0) {
        tear_ = -1;
        return false;
      }
      mem_[addr + i] = static_cast<uint8_t>(mem_[addr + i] & src[i]);
      if (tear_ > 0) tear_--;
    }
    return true;
  }

  bool erase(uint32_t addr) override {
    if (addr >= size_) return false;
    uint32_t base = addr - (addr % sector_);
    if (base + sector_ > size_) return false;
    memset(mem_ + base, 0xFF, sector_);
    return true;
  }

 private:
  uint32_t sector_;
  uint32_t size_;
  int tear_;
  uint8_t* mem_;
};
