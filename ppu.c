#include "ppu.h"
#include "bus.h"

static int scanline_cycles = 0;

static const uint32_t dmg_palette[4] = {
    0xFF9BBC0F, // Lightest green
    0xFF8BAC0F, // Light green
    0xFF306230, // Dark green
    0xFF0F380F  // Darkest green
};

static void update_stat_mode(uint8_t ly) {
    uint8_t stat = bus_read(0xFF41);
    uint8_t mode = 0;
    if (ly >= 144) {
        mode = 1;
    } else if (scanline_cycles < 80) {
        mode = 2;
    } else if (scanline_cycles < 252) {
        mode = 3;
    } else {
        mode = 0;
    }
    bus_write(0xFF41, (stat & 0xFC) | mode);
}

static void check_lyc(uint8_t ly) {
    uint8_t stat = bus_read(0xFF41);
    uint8_t lyc = bus_read(0xFF45);
    if (ly == lyc) {
        stat |= 0x04;
        if (stat & 0x40) {
            bus_request_interrupt(1); 
        }
    } else {
        stat &= ~0x04;
    }
    bus_write(0xFF41, stat);
}

static void render_scanline(uint8_t ly, uint32_t *fb) {
    uint8_t lcdc = bus_read(0xFF40);
    if (!(lcdc & 0x80)) {
        for (int px = 0; px < 160; px++) {
            fb[ly * 160 + px] = dmg_palette[0];
        }
        return;
    }

    uint8_t *vram = bus_get_vram();
    uint8_t bgp = bus_read(0xFF47);

    
    if (lcdc & 0x01) {
        uint8_t scy = bus_read(0xFF42);
        uint8_t scx = bus_read(0xFF43);
        uint16_t map_base = (lcdc & 0x08) ? 0x1C00 : 0x1800;
        bool unsigned_tiles = (lcdc & 0x10) != 0;

        uint8_t y = (ly + scy) & 0xFF;
        uint16_t tile_row = (y / 8) * 32;

        for (int px = 0; px < 160; px++) {
            uint8_t x = (px + scx) & 0xFF;
            uint16_t tile_col = x / 8;

            uint8_t tile_id = vram[map_base + tile_row + tile_col];
            uint16_t tile_addr = unsigned_tiles
                ? (tile_id * 16)
                : (0x1000 + ((int8_t)tile_id * 16));

            uint8_t line_in_tile = (y % 8) * 2;
            uint8_t byte1 = vram[tile_addr + line_in_tile];
            uint8_t byte2 = vram[tile_addr + line_in_tile + 1];

            int bit = 7 - (x % 8);
            uint8_t color_id = (((byte2 >> bit) & 1) << 1) | ((byte1 >> bit) & 1);
            uint8_t shade = (bgp >> (color_id * 2)) & 0x03;

            fb[ly * 160 + px] = dmg_palette[shade];
        }
    } else {
        for (int px = 0; px < 160; px++) {
            fb[ly * 160 + px] = dmg_palette[0];
        }
    }

    
    if (!(lcdc & 0x02)) return;

    uint8_t *oam = bus_get_oam();
    uint8_t sprite_height = (lcdc & 0x04) ? 16 : 8;

    for (int i = 0; i < 40; i++) {
        int sprite_y = oam[i * 4 + 0] - 16;
        int sprite_x = oam[i * 4 + 1] - 8;
        uint8_t tile_id = oam[i * 4 + 2];
        uint8_t attr = oam[i * 4 + 3];

        if (ly < sprite_y || ly >= sprite_y + sprite_height) continue;

        if (sprite_height == 16) tile_id &= 0xFE;

        int line = ly - sprite_y;
        if (attr & 0x40) {
            line = (sprite_height - 1) - line;
        }

        uint16_t tile_addr = (tile_id * 16) + (line * 2);
        uint8_t byte1 = vram[tile_addr];
        uint8_t byte2 = vram[tile_addr + 1];

        uint8_t obp = (attr & 0x10) ? bus_read(0xFF49) : bus_read(0xFF48);

        for (int sx = 0; sx < 8; sx++) {
            int px = sprite_x + sx;
            if (px < 0 || px >= 160) continue;

            int bit = (attr & 0x20) ? sx : (7 - sx);
            uint8_t color_id = (((byte2 >> bit) & 1) << 1) | ((byte1 >> bit) & 1);

            if (color_id == 0) continue; 

            if ((attr & 0x80) && fb[ly * 160 + px] != dmg_palette[bgp & 0x03]) {
                continue; 
            }

            uint8_t shade = (obp >> (color_id * 2)) & 0x03;
            fb[ly * 160 + px] = dmg_palette[shade];
        }
    }
}

bool ppu_step(int cycles, uint32_t *framebuffer) {
    scanline_cycles += cycles;
    uint8_t ly = bus_read(0xFF44);
    update_stat_mode(ly);

    if (scanline_cycles < 456) return false;
    scanline_cycles -= 456;

    if (ly < 144) {
        render_scanline(ly, framebuffer);
    }

    ly++;
    if (ly == 144) {
        bus_write(0xFF44, ly);
        check_lyc(ly);
        bus_request_interrupt(0); 
        return true;
    } else if (ly > 153) {
        ly = 0;
    }

    bus_write(0xFF44, ly);
    check_lyc(ly);
    return false;
}