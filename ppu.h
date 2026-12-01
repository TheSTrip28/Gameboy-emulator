#ifndef PPU_H
#define PPU_H

#include <stdint.h>
#include <stdbool.h>

bool ppu_step(int cycles, uint32_t *framebuffer);

#endif