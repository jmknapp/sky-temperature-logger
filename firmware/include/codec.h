#pragma once

#include "sky_types.h"

uint8_t crc8_smbus(const uint8_t* data, size_t len);
uint16_t crc16_ccitt(const uint8_t* data, size_t len);

void store_u16(uint8_t* p, uint16_t v);
void store_u32(uint8_t* p, uint32_t v);
uint16_t load_u16(const uint8_t* p);
uint32_t load_u32(const uint8_t* p);

TempRead interpret_mlx_raw(uint16_t raw, TempKind kind);

void pack_record(const SkyRecord& rec, uint8_t out[16]);
bool unpack_record(const uint8_t in[16], SkyRecord* rec);

void pack_record_slot(const SkyRecord& rec, uint8_t out[32]);
bool unpack_record_slot(const uint8_t in[32], SkyRecord* rec);
bool slot_bytes_empty(const uint8_t in[32]);

void pack_sector_header(uint32_t generation, uint32_t first_seq, uint8_t out[32]);
bool unpack_sector_header(const uint8_t in[32], uint32_t* generation, uint32_t* first_seq,
                          uint32_t* last_seq);

void pack_status(const StatusPacket& s, uint8_t out[kStatusBytes]);
bool unpack_status(const uint8_t in[kStatusBytes], StatusPacket* s);

void pack_config(const LoggerConfig& cfg, uint8_t out[kConfigBytes]);
bool unpack_config(const uint8_t in[kConfigBytes], LoggerConfig* cfg);

void pack_request(const DataRequest& r, uint8_t out[kRequestBytes]);
bool unpack_request(const uint8_t in[kRequestBytes], DataRequest* r);

void pack_live(int16_t sky_centi, int16_t ambient_centi, uint8_t flags, uint32_t device_ms,
               uint8_t out[kLiveBytes]);

void pack_clock(const ClockCommand& c, uint8_t out[kClockBytes]);
bool unpack_clock(const uint8_t in[kClockBytes], ClockCommand* c);

/* Advertising interval in 0.625 ms BLE units. */
uint16_t adv_interval_units(uint16_t interval_ms);
