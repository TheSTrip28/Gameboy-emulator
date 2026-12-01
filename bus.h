#ifndef BUS_H
#define BUS_H

#include <stdint.h>
#include <stdbool.h>

uint8_t *bus_get_vram(void);
void bus_request_interrupt(uint8_t bit);
void bus_tick_timers(int cycles);

bool bus_load_rom(const char *filename);


uint8_t bus_read(uint16_t addr);
void bus_write(uint16_t addr, uint8_t val);

void bus_set_key(uint8_t key_bit, bool is_dpad, bool pressed);
uint8_t *bus_get_oam(void);


uint16_t bus_read16(uint16_t addr);
void bus_write16(uint16_t addr, uint16_t val);

#endif 