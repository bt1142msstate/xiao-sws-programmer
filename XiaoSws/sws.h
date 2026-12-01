#pragma once

#include <Arduino.h>

typedef struct {
  uint32_t fall[9];
  uint32_t rise[9];
  uint8_t edges;
  bool valid;
} SwsRxDebug;

void sws_set_unit_ns(uint32_t ns);
uint32_t sws_get_unit_ns();
void sws_pin_idle();
void sws_write(uint32_t address, const uint8_t *data, size_t length);
void sws_write_u8(uint32_t address, uint8_t value);
size_t sws_read(uint32_t address, uint8_t *data, size_t length);
const SwsRxDebug *sws_last_rx_debug();
void sws_link_ticks(uint32_t *last_ok, uint32_t *last_fail);
void sws_cpu_stop();
void sws_cpu_run();
size_t sws_flash_read(uint32_t address, uint8_t *buffer, size_t length);
bool sws_flash_jedec(uint8_t id[3]);
bool sws_flash_writable();
bool sws_flash_erase_sector(uint32_t address);
bool sws_flash_program(uint32_t address, const uint8_t *data, size_t length);
