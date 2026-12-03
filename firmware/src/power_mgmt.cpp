#include <Arduino.h>

void power_down_unused() {
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_RED, HIGH);
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_BLUE, HIGH);

  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
  pinMode(PIN_PDM_PWR, OUTPUT);
  digitalWrite(PIN_PDM_PWR, LOW);
}

void led_fault_pulse() {
  digitalWrite(LED_RED, LOW);
  delay(20);
  digitalWrite(LED_RED, HIGH);
}

void watchdog_start() {
#if SKY_ENABLE_WATCHDOG
  if (NRF_WDT->RUNSTATUS) return;
  NRF_WDT->CONFIG = 0x1;
  NRF_WDT->CRV = 7200ul * 32768ul;
  NRF_WDT->RREN = 0x1;
  NRF_WDT->TASKS_START = 1;
#else
  (void)0;
#endif
}

void watchdog_feed() {
#if SKY_ENABLE_WATCHDOG
  NRF_WDT->RR[0] = 0x6E524635;
#else
  (void)0;
#endif
}
