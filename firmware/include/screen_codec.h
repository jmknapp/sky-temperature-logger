#pragma once

#include "screen_types.h"

void screen_config_defaults(LoggerConfig* cfg);
void screen_config_clamp(LoggerConfig* cfg);
bool unpack_screen_config(const uint8_t in[32], LoggerConfig* cfg);

void pack_screen_record(const ScreenRecord& rec, uint8_t out[20]);
bool unpack_screen_record(const uint8_t in[20], ScreenRecord* rec);

void pack_screen_slot(const ScreenRecord& rec, uint8_t out[32]);
bool unpack_screen_slot(const uint8_t in[32], ScreenRecord* rec);

void pack_screen_header(uint32_t generation, uint32_t first_seq, uint8_t out[32]);
bool unpack_screen_header(const uint8_t in[32], uint32_t* generation, uint32_t* first_seq,
                          uint32_t* last_seq);

void pack_screen_status(const ScreenStatus& s, uint8_t out[kScreenStatusBytes]);
bool unpack_screen_status(const uint8_t in[kScreenStatusBytes], ScreenStatus* s);

void pack_screen_live(int16_t temp_centi, uint16_t humidity_centi, uint32_t pressure_pa, uint16_t flags,
                      uint32_t device_ms, uint8_t out[kScreenLiveBytes]);
