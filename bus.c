#include "bus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *rom_data = NULL;
static size_t rom_size = 0;

static int div_cycles = 0;
static int tima_cycles = 0;
static uint8_t dpad_state = 0x0F;   
static uint8_t button_state = 0x0F;
static uint8_t vram[0x2000];  
static uint8_t eram[0x2000];   
static uint8_t wram[0x2000];   
static uint8_t oam[0xA0];      
static uint8_t io[0x80];       
static uint8_t hram[0x7F];     
static uint8_t ie_reg = 0;     

bool bus_load_rom(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) {
        perror("Failed to open ROM");
        return false;
    }

    fseek(f, 0, SEEK_END);
    rom_size = ftell(f);
    rewind(f);

    rom_data = (uint8_t *)malloc(rom_size);
    if (!rom_data) {
        fclose(f);
        return false;
    }

    if (fread(rom_data, 1, rom_size, f) != rom_size) {
        free(rom_data);
        fclose(f);
        return false;
    }
    fclose(f);


    char title[17] = {0};
    memcpy(title, &rom_data[0x0134], 16);
    uint8_t cart_type = rom_data[0x0147];
    uint8_t rom_banks = 2 << rom_data[0x0148];

    printf("=== Cartridge Loaded ===\n");
    printf("Title     : %s\n", title);
    printf("Type      : 0x%02X (0x00 = ROM ONLY, 0x01 = MBC1)\n", cart_type);
    printf("ROM Size  : %zu bytes (%d banks)\n\n", rom_size, rom_banks);

    return true;
}

uint8_t bus_read(uint16_t addr) {
    if (addr < 0x8000) {
        return (addr < rom_size) ? rom_data[addr] : 0xFF;
    } else if (addr < 0xA000) {
        return vram[addr - 0x8000];
    } else if (addr < 0xC000) {
        return eram[addr - 0xA000];
    } else if (addr < 0xE000) {
        return wram[addr - 0xC000];
    } else if (addr < 0xFE00) {
        return wram[addr - 0xE000];
    } else if (addr < 0xFEA0) {
        return oam[addr - 0xFE00];
    } else if (addr < 0xFF00) {
        return 0xFF;
    } else if (addr < 0xFF80) {
        if (addr == 0xFF00) {
        uint8_t select = io[0x00] & 0x30;
        uint8_t res = select | 0xCF;
        if (!(select & 0x10)) res &= (0xF0 | dpad_state);   
        if (!(select & 0x20)) res &= (0xF0 | button_state); 
        return res;
    }
        return io[addr - 0xFF00];
    } else if (addr < 0xFFFF) {
        return hram[addr - 0xFF80];
    } else {
        return ie_reg;
    }
}

void bus_write(uint16_t addr, uint8_t val) {
    if (addr == 0xFF04) {
        io[0x04] = 0;
        div_cycles = 0;
        return;
    }
    if (addr < 0x8000) {
        
        return;
    } else if (addr < 0xA000) {
        vram[addr - 0x8000] = val;
    } else if (addr < 0xC000) {
        eram[addr - 0xA000] = val;
    } else if (addr < 0xE000) {
        wram[addr - 0xC000] = val;
    } else if (addr < 0xFE00) {
        wram[addr - 0xE000] = val;
    } else if (addr < 0xFEA0) {
        oam[addr - 0xFE00] = val;
    } else if (addr < 0xFF00) {
        return;
    } else if (addr < 0xFF80) {
        io[addr - 0xFF00] = val;
        
        if (addr == 0xFF02 && val == 0x81) {
            printf("%c", io[0x01]);
            fflush(stdout);
        }
        if (addr == 0xFF46) {
        uint16_t src = (uint16_t)val << 8;
        for (int i = 0; i < 0xA0; i++) {
            oam[i] = bus_read(src + i);
        }
        io[0x46] = val;
        return;
    }
    } else if (addr < 0xFFFF) {
        hram[addr - 0xFF80] = val;
    } else {
        ie_reg = val;
    }
}

uint16_t bus_read16(uint16_t addr) {
    uint8_t lo = bus_read(addr);
    uint8_t hi = bus_read(addr + 1);
    return (hi << 8) | lo;
}

void bus_write16(uint16_t addr, uint16_t val) {
    bus_write(addr, val & 0xFF);
    bus_write(addr + 1, (val >> 8) & 0xFF);
}

uint8_t *bus_get_vram(void) {
    return vram;
}

void bus_request_interrupt(uint8_t bit) {
    io[0x0F] |= (1 << bit); 
}


void bus_tick_timers(int cycles) {
    
    div_cycles += cycles;
    while (div_cycles >= 256) {
        div_cycles -= 256;
        io[0x04]++;
    }

    uint8_t tac = io[0x07];
    if (!(tac & 0x04)) return;

    int threshold = 1024;
    switch (tac & 0x03) {
        case 0: threshold = 1024; break;
        case 1: threshold = 16;   break;
        case 2: threshold = 64;   break;
        case 3: threshold = 256;  break;
    }

    tima_cycles += cycles;
    while (tima_cycles >= threshold) {
        tima_cycles -= threshold;
        if (io[0x05] == 0xFF) {
            io[0x05] = io[0x06];     
            bus_request_interrupt(2); 
        } else {
            io[0x05]++;
        }
    }
}

void bus_set_key(uint8_t key_bit, bool is_dpad, bool pressed) {
    uint8_t *target = is_dpad ? &dpad_state : &button_state;
    if (pressed) {
        *target &= ~(1 << key_bit); 
        bus_request_interrupt(4);  
    } else {
        *target |= (1 << key_bit);  
    }
}

uint8_t *bus_get_oam(void) {
    return oam;
}