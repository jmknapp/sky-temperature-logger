#pragma once

#include "flash_device.h"

class QspiFlash : public FlashDevice {
 public:
  bool begin();
  uint32_t size() const override;
  uint32_t sector_size() const override;
  bool read(uint32_t addr, uint8_t* dst, size_t len) override;
  bool program(uint32_t addr, const uint8_t* src, size_t len) override;
  bool erase(uint32_t addr) override;
  /* Deep power-down, then the QSPI peripheral off. Call this before an idle
   * wait. read/program/erase wake the chip again. Sleeping after every
   * transaction would add the wake delay to each mount and sync read. */
  void sleep_chip();
  bool ok() const { return ok_; }

 private:
  void wake_chip();
  bool ok_;
  bool awake_;
  uint32_t size_;
  uint32_t sector_;
};
