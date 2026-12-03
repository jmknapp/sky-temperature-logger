#pragma once

#include <stdint.h>

class Clock {
 public:
  void begin();
  void sync(uint32_t unix_utc);
  bool valid() const { return valid_; }
  uint32_t now_unix() const;
  uint32_t rtc_seconds() const;
  uint64_t ticks() const;

 private:
  volatile uint32_t overflows_;
  uint64_t sync_ticks_;
  uint32_t sync_unix_;
  bool valid_;
  friend void clock_overflow_isr();
};

void clock_overflow_isr();
Clock& clock_instance();
