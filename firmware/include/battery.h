#pragma once

#include <stdint.h>

void battery_begin();
uint16_t battery_read_mv();
bool battery_charging();
bool battery_present(uint16_t mv);
bool battery_warn(uint16_t mv);
bool battery_critical(uint16_t mv);
