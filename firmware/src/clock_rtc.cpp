#include "clock_rtc.h"

#include <Arduino.h>

static Clock g_clock;

Clock& clock_instance() { return g_clock; }

void clock_overflow_isr() { g_clock.overflows_++; }

extern "C" void RTC2_IRQHandler(void) {
  if (NRF_RTC2->EVENTS_OVRFLW) {
    NRF_RTC2->EVENTS_OVRFLW = 0;
    clock_overflow_isr();
  }
}

void Clock::begin() {
  overflows_ = 0;
  sync_ticks_ = 0;
  sync_unix_ = 0;
  valid_ = false;
  NRF_RTC2->TASKS_STOP = 1;
  NRF_RTC2->TASKS_CLEAR = 1;
  NRF_RTC2->PRESCALER = 0;
  NRF_RTC2->EVENTS_OVRFLW = 0;
  NRF_RTC2->INTENSET = RTC_INTENSET_OVRFLW_Msk;
  NVIC_SetPriority(RTC2_IRQn, 6);
  NVIC_ClearPendingIRQ(RTC2_IRQn);
  NVIC_EnableIRQ(RTC2_IRQn);
  NRF_RTC2->TASKS_START = 1;
}

void Clock::sync(uint32_t unix_utc) {
  sync_ticks_ = ticks();
  sync_unix_ = unix_utc;
  valid_ = true;
}

uint64_t Clock::ticks() const {
  const uint32_t ovf1 = overflows_;
  uint32_t counter = NRF_RTC2->COUNTER & 0x00FFFFFFu;
  const uint32_t ovf2 = overflows_;
  if (ovf1 != ovf2) counter = NRF_RTC2->COUNTER & 0x00FFFFFFu;
  return (static_cast<uint64_t>(ovf2) << 24) | counter;
}

uint32_t Clock::now_unix() const {
  if (!valid_) return 0;
  const uint64_t elapsed = ticks() - sync_ticks_;
  return sync_unix_ + static_cast<uint32_t>(elapsed / 32768ull);
}

uint32_t Clock::rtc_seconds() const {
  return static_cast<uint32_t>(ticks() / 32768ull);
}
