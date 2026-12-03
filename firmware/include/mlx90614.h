#pragma once

#include "sky_types.h"

#include <stdint.h>

enum MlxStatus { kMlxOk = 0, kMlxNoDevice, kMlxPecFail, kMlxShortRead };

class Mlx90614 {
 public:
  Mlx90614();
  bool begin(uint8_t address = kMlxAddress);
  MlxStatus read_temperatures(TempRead* object, TempRead* ambient);
  bool sleep();
  void wake();
  bool sleeping() const { return sleeping_; }
  MlxStatus last_status() const { return last_; }
  uint16_t last_raw_object() const { return last_raw_object_; }
  uint16_t last_raw_ambient() const { return last_raw_ambient_; }

 private:
  MlxStatus read_word(uint8_t command, uint16_t* raw);
  uint8_t addr_;
  bool sleeping_;
  MlxStatus last_;
  uint16_t last_raw_object_;
  uint16_t last_raw_ambient_;
};

const char* mlx_status_text(MlxStatus status);
