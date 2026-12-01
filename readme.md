# Game Boy Emulator in C

A Nintendo Game Boy (DMG) emulator written from scratch in C using SDL2, built with a cycle-accurate CPU/PPU loop.

## Project Structure
- `main.c` — SDL2 window initialization, frame pacing (59.73 FPS), input polling, and main emulation loop.
- `cpu.c` / `cpu.h` — Sharp LR35902 opcode decoder, ALU flag logic, and interrupt handling.
- `ppu.c` / `ppu.h` — Scanline renderer, tile decoding, and OAM sprite pipeline.
- `bus.c` / `bus.h` — Memory map (`0x0000–0xFFFF`), I/O registers, OAM DMA, and timer ticking.

## Build & Run
Requires `gcc` and `SDL2`:

```bash
gcc main.c bus.c cpu.c ppu.c -o gbemu -lSDL2 -Wall -Wextra
./gbemu path/to/rom.gb