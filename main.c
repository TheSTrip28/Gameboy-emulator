#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <stdio.h>
#include "bus.h"
#include "cpu.h"
#include "ppu.h"

static void handle_key(SDL_Keycode sym, bool pressed) {
    switch (sym) {
        
        case SDLK_RIGHT:     bus_set_key(0, true, pressed); break;
        case SDLK_LEFT:      bus_set_key(1, true, pressed); break;
        case SDLK_UP:        bus_set_key(2, true, pressed); break;
        case SDLK_DOWN:      bus_set_key(3, true, pressed); break;

        
        case SDLK_z:         bus_set_key(0, false, pressed); break; // A
        case SDLK_x:         bus_set_key(1, false, pressed); break; // B
        case SDLK_RSHIFT:
        case SDLK_BACKSPACE: bus_set_key(2, false, pressed); break; // Select
        case SDLK_RETURN:    bus_set_key(3, false, pressed); break; // Start
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2 || !bus_load_rom(argv[1])) return 1;

    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window *win = SDL_CreateWindow("GB Emulator", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, 160 * 4, 144 * 4, 0);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, 160, 144);

    uint32_t framebuffer[160 * 144] = {0};
    CPU cpu;
    cpu_init(&cpu);
   

    bool running = true;
    SDL_Event e;
    const double target_frame_ms = 1000.0 / 59.7275; // (16.7427 ms)
    uint64_t perf_freq = SDL_GetPerformanceFrequency();
    uint64_t frame_start = SDL_GetPerformanceCounter();

    while (running) {
        int cycles = cpu_step(&cpu);
        cycles += cpu_handle_interrupts(&cpu);
        bus_tick_timers(cycles);

        if (ppu_step(cycles, framebuffer)) {
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) running = false;
                else if (e.type == SDL_KEYDOWN && !e.key.repeat) handle_key(e.key.keysym.sym, true);
                else if (e.type == SDL_KEYUP) handle_key(e.key.keysym.sym, false);
            }

            SDL_UpdateTexture(tex, NULL, framebuffer, 160 * sizeof(uint32_t));
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren);

            
            double elapsed_ms;
            do {
                uint64_t now = SDL_GetPerformanceCounter();
                elapsed_ms = (double)(now - frame_start) * 1000.0 / (double)perf_freq;
                if (target_frame_ms - elapsed_ms > 2.0) {
                    SDL_Delay(1);
                }
            } while (elapsed_ms < target_frame_ms);

            frame_start = SDL_GetPerformanceCounter();
        }
    }

    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}