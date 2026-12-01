#ifndef CPU_H
#define CPU_H

#include <stdint.h>
#include <stdbool.h>

// Flag bit positions in the F register
#define FLAG_Z (1 << 7) // Zero Flag
#define FLAG_N (1 << 6) // Subtract Flag (BCD)
#define FLAG_H (1 << 5) // Half Carry Flag (BCD)
#define FLAG_C (1 << 4) // Carry Flag

typedef struct {
    // Little-endian paired registers
    union {
        struct { uint8_t f; uint8_t a; };
        uint16_t af;
    };
    union {
        struct { uint8_t c; uint8_t b; };
        uint16_t bc;
    };
    union {
        struct { uint8_t e; uint8_t d; };
        uint16_t de;
    };
    union {
        struct { uint8_t l; uint8_t h; };
        uint16_t hl;
    };

    uint16_t sp; // Stack Pointer
    uint16_t pc; // Program Counter

    bool ime;    
    bool halted;
} CPU;

void cpu_init(CPU *cpu);
int cpu_step(CPU *cpu); 
int cpu_handle_interrupts(CPU *cpu);
#endif // CPU_H