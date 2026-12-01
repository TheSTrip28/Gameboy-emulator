#include "cpu.h"
#include "bus.h"
#include <stdio.h>
#include <stdlib.h>

static inline void set_flag(CPU *cpu, uint8_t flag, bool cond) {
    if (cond) cpu->f |= flag;
    else      cpu->f &= ~flag;
    cpu->f &= 0xF0; 
}

static inline bool get_flag(CPU *cpu, uint8_t flag) {
    return (cpu->f & flag) != 0;
}

void cpu_init(CPU *cpu) {
    
    cpu->af = 0x01B0;
    cpu->bc = 0x0013;
    cpu->de = 0x00D8;
    cpu->hl = 0x014D;
    cpu->sp = 0xFFFE;
    cpu->pc = 0x0100;
    cpu->ime = false;
    cpu->halted = false;
}
static inline uint8_t alu_inc(CPU *cpu, uint8_t val) {
    uint8_t res = val + 1;
    set_flag(cpu, FLAG_Z, res == 0);
    set_flag(cpu, FLAG_N, false);
    set_flag(cpu, FLAG_H, (val & 0x0F) == 0x0F); 
    return res;
}

static inline uint8_t alu_dec(CPU *cpu, uint8_t val) {
    uint8_t res = val - 1;
    set_flag(cpu, FLAG_Z, res == 0);
    set_flag(cpu, FLAG_N, true);
    set_flag(cpu, FLAG_H, (val & 0x0F) == 0x00); 
    return res;
}

int cpu_handle_interrupts(CPU *cpu) {
    uint8_t ie = bus_read(0xFFFF);
    uint8_t if_flag = bus_read(0xFF0F);
    uint8_t pending = ie & if_flag & 0x1F;

    if (pending == 0) return 0;

    cpu->halted = false; 
    if (!cpu->ime) return 0;

    for (int bit = 0; bit < 5; bit++) {
        if (pending & (1 << bit)) {
            cpu->ime = false;
            bus_write(0xFF0F, if_flag & ~(1 << bit)); 

            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->pc);
            cpu->pc = 0x0040 + (bit * 8); 
            return 20; 
        }
    }
    return 0;
}

static inline void alu_add(CPU *cpu, uint8_t val, bool with_carry) {
    uint8_t c = (with_carry && get_flag(cpu, FLAG_C)) ? 1 : 0;
    uint16_t res = cpu->a + val + c;
    set_flag(cpu, FLAG_Z, (res & 0xFF) == 0);
    set_flag(cpu, FLAG_N, false);
    set_flag(cpu, FLAG_H, ((cpu->a & 0x0F) + (val & 0x0F) + c) > 0x0F);
    set_flag(cpu, FLAG_C, res > 0xFF);
    cpu->a = (uint8_t)res;
}

static inline void alu_sub(CPU *cpu, uint8_t val, bool with_carry) {
    uint8_t c = (with_carry && get_flag(cpu, FLAG_C)) ? 1 : 0;
    int res = (int)cpu->a - (int)val - (int)c;
    set_flag(cpu, FLAG_Z, (res & 0xFF) == 0);
    set_flag(cpu, FLAG_N, true);
    set_flag(cpu, FLAG_H, ((int)(cpu->a & 0x0F) - (int)(val & 0x0F) - (int)c) < 0);
    set_flag(cpu, FLAG_C, res < 0);
    cpu->a = (uint8_t)res;
}

static inline void alu_add16(CPU *cpu, uint16_t val) {
    uint32_t res = (uint32_t)cpu->hl + (uint32_t)val;
    set_flag(cpu, FLAG_N, false);
    set_flag(cpu, FLAG_H, ((cpu->hl & 0x0FFF) + (val & 0x0FFF)) > 0x0FFF);
    set_flag(cpu, FLAG_C, res > 0xFFFF);
    cpu->hl = (uint16_t)res;
}

static inline uint8_t reg_read(CPU *cpu, uint8_t idx) {
    switch (idx) {
        case 0: return cpu->b;
        case 1: return cpu->c;
        case 2: return cpu->d;
        case 3: return cpu->e;
        case 4: return cpu->h;
        case 5: return cpu->l;
        case 6: return bus_read(cpu->hl);
        case 7: return cpu->a;
        default: return 0;
    }
}

static inline void reg_write(CPU *cpu, uint8_t idx, uint8_t val) {
    switch (idx) {
        case 0: cpu->b = val; break;
        case 1: cpu->c = val; break;
        case 2: cpu->d = val; break;
        case 3: cpu->e = val; break;
        case 4: cpu->h = val; break;
        case 5: cpu->l = val; break;
        case 6: bus_write(cpu->hl, val); break;
        case 7: cpu->a = val; break;
    }
}

static int execute_cb(CPU *cpu) {
    uint8_t cb = bus_read(cpu->pc++);
    uint8_t r_idx = cb & 0x07;
    uint8_t bit = (cb >> 3) & 0x07;
    uint8_t val = reg_read(cpu, r_idx);
    int cycles = (r_idx == 6) ? 16 : 8;

    if (cb < 0x40) {
        
        uint8_t op = (cb >> 3) & 0x07;
        uint8_t carry = 0;
        switch (op) {
            case 0: // RLC
                carry = (val >> 7) & 1;
                val = (val << 1) | carry;
                break;
            case 1: // RRC
                carry = val & 1;
                val = (val >> 1) | (carry << 7);
                break;
            case 2: // RL
                carry = (val >> 7) & 1;
                val = (val << 1) | (get_flag(cpu, FLAG_C) ? 1 : 0);
                break;
            case 3: // RR
                carry = val & 1;
                val = (val >> 1) | (get_flag(cpu, FLAG_C) ? 0x80 : 0);
                break;
            case 4: // SLA
                carry = (val >> 7) & 1;
                val <<= 1;
                break;
            case 5: // SRA
                carry = val & 1;
                val = (val >> 1) | (val & 0x80);
                break;
            case 6: 
                carry = 0;
                val = ((val & 0x0F) << 4) | ((val & 0xF0) >> 4);
                break;
            case 7: // SRL
                carry = val & 1;
                val >>= 1;
                break;
        }
        set_flag(cpu, FLAG_Z, val == 0);
        set_flag(cpu, FLAG_N, false);
        set_flag(cpu, FLAG_H, false);
        set_flag(cpu, FLAG_C, carry != 0);
        reg_write(cpu, r_idx, val);
    } else if (cb < 0x80) {
        // BIT b, r (Test bit b)
        set_flag(cpu, FLAG_Z, (val & (1 << bit)) == 0);
        set_flag(cpu, FLAG_N, false);
        set_flag(cpu, FLAG_H, true);
        if (r_idx == 6) cycles = 12; 
    } else if (cb < 0xC0) {
        
        val &= ~(1 << bit);
        reg_write(cpu, r_idx, val);
    } else {
        
        val |= (1 << bit);
        reg_write(cpu, r_idx, val);
    }
    return cycles;
}

int cpu_step(CPU *cpu) {
    if (cpu->halted) return 4;
    uint16_t orig_pc = cpu->pc;
    uint8_t opcode = bus_read(cpu->pc++);

    switch (opcode) {
        case 0x00: // NOP
            return 4;

        case 0x01: // LD BC, d16
            cpu->bc = bus_read16(cpu->pc);
            cpu->pc += 2;
            return 12;

        case 0x04: cpu->b = alu_inc(cpu, cpu->b); return 4; // INC B
        case 0x05: cpu->b = alu_dec(cpu, cpu->b); return 4; // DEC B
        case 0x0C: cpu->c = alu_inc(cpu, cpu->c); return 4; // INC C
        case 0x0D: cpu->c = alu_dec(cpu, cpu->c); return 4; // DEC C
        case 0x14: cpu->d = alu_inc(cpu, cpu->d); return 4; // INC D
        case 0x15: cpu->d = alu_dec(cpu, cpu->d); return 4; // DEC D
        case 0x1C: cpu->e = alu_inc(cpu, cpu->e); return 4; // INC E
        case 0x1D: cpu->e = alu_dec(cpu, cpu->e); return 4; // DEC E
        case 0x24: cpu->h = alu_inc(cpu, cpu->h); return 4; // INC H
        case 0x25: cpu->h = alu_dec(cpu, cpu->h); return 4; // DEC H
        case 0x2C: cpu->l = alu_inc(cpu, cpu->l); return 4; // INC L
        case 0x2D: cpu->l = alu_dec(cpu, cpu->l); return 4; // DEC L
        case 0x3C: cpu->a = alu_inc(cpu, cpu->a); return 4; // INC A
        case 0x3D: cpu->a = alu_dec(cpu, cpu->a); return 4; // DEC A

        case 0x06: // LD B, d8
            cpu->b = bus_read(cpu->pc++);
            return 8;

        case 0x0E: // LD C, d8
            cpu->c = bus_read(cpu->pc++);
            return 8;

        case 0x21: // LD HL, d16
            cpu->hl = bus_read16(cpu->pc);
            cpu->pc += 2;
            return 12;

        case 0x31: // LD SP, d16
            cpu->sp = bus_read16(cpu->pc);
            cpu->pc += 2;
            return 12;

        case 0x3E: // LD A, d8
            cpu->a = bus_read(cpu->pc++);
            return 8;

        case 0xC3: // JP a16
            cpu->pc = bus_read16(cpu->pc);
            return 16;

        case 0x34: { // INC (HL)
            uint8_t val = alu_inc(cpu, bus_read(cpu->hl));
            bus_write(cpu->hl, val);
            return 12;
        }

        
        case 0x09: alu_add16(cpu, cpu->bc); return 8; // ADD HL, BC
        case 0x19: alu_add16(cpu, cpu->de); return 8; // ADD HL, DE
        case 0x29: alu_add16(cpu, cpu->hl); return 8; // ADD HL, HL
        case 0x39: alu_add16(cpu, cpu->sp); return 8; // ADD HL, SP

        case 0xF9: // LD SP, HL
            cpu->sp = cpu->hl;
            return 8;

        case 0x08: { // LD (a16), SP
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            bus_write16(addr, cpu->sp);
            return 20;
        }

        case 0xE8: { 
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            uint16_t sp = cpu->sp;
            set_flag(cpu, FLAG_Z, false);
            set_flag(cpu, FLAG_N, false);
            set_flag(cpu, FLAG_H, ((sp & 0x0F) + (offset & 0x0F)) > 0x0F);
            set_flag(cpu, FLAG_C, ((sp & 0xFF) + (offset & 0xFF)) > 0xFF);
            cpu->sp = sp + offset;
            return 16;
        }

        case 0x22: // LD (HL+), A
            bus_write(cpu->hl++, cpu->a);
            return 8;

        case 0x10: 
            cpu->pc++;
            return 4;

        
        case 0xD2: { // JP NC, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (!get_flag(cpu, FLAG_C)) { cpu->pc = addr; return 16; }
            return 12;
        }

        case 0xDA: { // JP C, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (get_flag(cpu, FLAG_C)) { cpu->pc = addr; return 16; }
            return 12;
        }

    
        case 0xC4: { // CALL NZ, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (!get_flag(cpu, FLAG_Z)) {
                cpu->sp -= 2;
                bus_write16(cpu->sp, cpu->pc);
                cpu->pc = addr;
                return 24;
            }
            return 12;
        }

        case 0xCC: { // CALL Z, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (get_flag(cpu, FLAG_Z)) {
                cpu->sp -= 2;
                bus_write16(cpu->sp, cpu->pc);
                cpu->pc = addr;
                return 24;
            }
            return 12;
        }

        case 0xD4: { // CALL NC, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (!get_flag(cpu, FLAG_C)) {
                cpu->sp -= 2;
                bus_write16(cpu->sp, cpu->pc);
                cpu->pc = addr;
                return 24;
            }
            return 12;
        }

        case 0xDC: { // CALL C, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (get_flag(cpu, FLAG_C)) {
                cpu->sp -= 2;
                bus_write16(cpu->sp, cpu->pc);
                cpu->pc = addr;
                return 24;
            }
            return 12;
        }

        case 0xF8: { // LD HL, SP+r8
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            uint16_t sp = cpu->sp;
            set_flag(cpu, FLAG_Z, false);
            set_flag(cpu, FLAG_N, false);
            set_flag(cpu, FLAG_H, ((sp & 0x0F) + (offset & 0x0F)) > 0x0F);
            set_flag(cpu, FLAG_C, ((sp & 0xFF) + (offset & 0xFF)) > 0xFF);
            cpu->hl = sp + offset;
            return 12;
        }

        case 0x35: { // DEC (HL)
            uint8_t val = alu_dec(cpu, bus_read(cpu->hl));
            bus_write(cpu->hl, val);
            return 12;
        }

        case 0x07: { 
            uint8_t carry = (cpu->a >> 7) & 1;
            cpu->a = (cpu->a << 1) | carry;
            cpu->f = carry ? FLAG_C : 0;
            return 4;
        }

        case 0x0F: { 
            uint8_t carry = cpu->a & 1;
            cpu->a = (cpu->a >> 1) | (carry << 7);
            cpu->f = carry ? FLAG_C : 0;
            return 4;
        }

        case 0x17: { 
            uint8_t carry = (cpu->a >> 7) & 1;
            cpu->a = (cpu->a << 1) | (get_flag(cpu, FLAG_C) ? 1 : 0);
            cpu->f = carry ? FLAG_C : 0;
            return 4;
        }

        case 0x1F: { 
            uint8_t carry = cpu->a & 1;
            cpu->a = (cpu->a >> 1) | (get_flag(cpu, FLAG_C) ? 0x80 : 0);
            cpu->f = carry ? FLAG_C : 0;
            return 4;
        }

        case 0x2F: // CPL
            cpu->a = ~cpu->a;
            set_flag(cpu, FLAG_N, true);
            set_flag(cpu, FLAG_H, true);
            return 4;

        case 0x37: // SCF 
            set_flag(cpu, FLAG_N, false);
            set_flag(cpu, FLAG_H, false);
            set_flag(cpu, FLAG_C, true);
            return 4;

        case 0x3F: // CCF 
            set_flag(cpu, FLAG_N, false);
            set_flag(cpu, FLAG_H, false);
            set_flag(cpu, FLAG_C, !get_flag(cpu, FLAG_C));
            return 4;

        case 0x27: { // DAA 
            uint8_t adjust = 0;
            bool carry = get_flag(cpu, FLAG_C);
            if (!get_flag(cpu, FLAG_N)) {
                if (get_flag(cpu, FLAG_H) || (cpu->a & 0x0F) > 0x09) adjust |= 0x06;
                if (carry || cpu->a > 0x99) { adjust |= 0x60; carry = true; }
                cpu->a += adjust;
            } else {
                if (get_flag(cpu, FLAG_H)) adjust |= 0x06;
                if (carry) adjust |= 0x60;
                cpu->a -= adjust;
            }
            set_flag(cpu, FLAG_Z, cpu->a == 0);
            set_flag(cpu, FLAG_H, false);
            set_flag(cpu, FLAG_C, carry);
            return 4;
        }

        case 0xF3: 
            cpu->ime = false;
            return 4;

        case 0xFB: 
            cpu->ime = true;
            return 4;
        case 0x32: // 
            bus_write(cpu->hl, cpu->a);
            cpu->hl--;
            return 8;
       
        case 0x11:
            cpu->de = bus_read16(cpu->pc);
            cpu->pc += 2;
            return 12;

        case 0xC1: 
            cpu->bc = bus_read16(cpu->sp);
            cpu->sp += 2;
            return 12;

        case 0xC5: 
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->bc);
            return 16;

        case 0xD1: 
            cpu->de = bus_read16(cpu->sp);
            cpu->sp += 2;
            return 12;

        case 0x20: { 
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            if (!get_flag(cpu, FLAG_Z)) {
                cpu->pc += offset;
                return 12;
            }
            return 8;
        }

        case 0xD5: // PUSH DE
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->de);
            return 16;

        case 0xE1: // POP HL
            cpu->hl = bus_read16(cpu->sp);
            cpu->sp += 2;
            return 12;

        case 0xE5: // PUSH HL
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->hl);
            return 16;

        case 0xF1: // POP AF
            cpu->af = bus_read16(cpu->sp) & 0xFFF0;
            cpu->sp += 2;
            return 12;

        case 0xF5: // PUSH AF
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->af);
            return 16;

        
        case 0xCD: { // CALL a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->pc);
            cpu->pc = addr;
            return 24;
        }

        case 0xC9: // RET
            cpu->pc = bus_read16(cpu->sp);
            cpu->sp += 2;
            return 16;

        case 0xD9: 
            cpu->pc = bus_read16(cpu->sp);
            cpu->sp += 2;
            cpu->ime = true;
            return 16;

        
        case 0x18: { // JR r8 
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            cpu->pc += offset;
            return 12;
        }

        case 0x28: { // JR Z, r8
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            if (get_flag(cpu, FLAG_Z)) {
                cpu->pc += offset;
                return 12;
            }
            return 8;
        }

        case 0x30: { // JR NC, r8
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            if (!get_flag(cpu, FLAG_C)) {
                cpu->pc += offset;
                return 12;
            }
            return 8;
        }


        case 0x03: cpu->bc++; return 8; // INC BC
        case 0x13: cpu->de++; return 8; // INC DE
        case 0x23: cpu->hl++; return 8; // INC HL
        case 0x33: cpu->sp++; return 8; // INC SP


        case 0x0B: cpu->bc--; return 8; // DEC BC
        case 0x1B: cpu->de--; return 8; // DEC DE
        case 0x2B: cpu->hl--; return 8; // DEC HL
        case 0x3B: cpu->sp--; return 8; // DEC SP

        case 0x38: { // JR C, r8
            int8_t offset = (int8_t)bus_read(cpu->pc++);
            if (get_flag(cpu, FLAG_C)) {
                cpu->pc += offset;
                return 12;
            }
            return 8;
        }

        case 0xCA: { // JP Z, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (get_flag(cpu, FLAG_Z)) {
                cpu->pc = addr;
                return 16;
            }
            return 12;
        }

        case 0xC2: { // JP NZ, a16
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            if (!get_flag(cpu, FLAG_Z)) {
                cpu->pc = addr;
                return 16;
            }
            return 12;
        }

        
        case 0x16: cpu->d = bus_read(cpu->pc++); return 8;           // LD D, d8
        case 0x1E: cpu->e = bus_read(cpu->pc++); return 8;           // LD E, d8
        case 0x26: cpu->h = bus_read(cpu->pc++); return 8;           // LD H, d8
        case 0x2E: cpu->l = bus_read(cpu->pc++); return 8;           // LD L, d8
        case 0x36: bus_write(cpu->hl, bus_read(cpu->pc++)); return 12; // LD (HL), d8

        case 0x1A: cpu->a = bus_read(cpu->de); return 8;             // LD A, (DE)
        case 0x2A: cpu->a = bus_read(cpu->hl++); return 8;           // LD A, (HL+)
        case 0x3A: cpu->a = bus_read(cpu->hl--); return 8;           // LD A, (HL-)        

        case 0xEA: { // LD (a16), A
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            bus_write(addr, cpu->a);
            return 16;
        }

        case 0xFA: { // LD A
            uint16_t addr = bus_read16(cpu->pc);
            cpu->pc += 2;
            cpu->a = bus_read(addr);
            return 16;
        }

        


        case 0xFE: { 
            uint8_t val = bus_read(cpu->pc++);
            set_flag(cpu, FLAG_Z, cpu->a == val);
            set_flag(cpu, FLAG_N, true);
            set_flag(cpu, FLAG_H, (cpu->a & 0x0F) < (val & 0x0F));
            set_flag(cpu, FLAG_C, cpu->a < val);
            return 8;
        }

        
        case 0xCB:
            return execute_cb(cpu);

        
        case 0xE0: 
            bus_write(0xFF00 + bus_read(cpu->pc++), cpu->a);
            return 12;

        case 0xF0: 
            cpu->a = bus_read(0xFF00 + bus_read(cpu->pc++));
            return 12;

        case 0xE2: 
            bus_write(0xFF00 + cpu->c, cpu->a);
            return 8;

        case 0xF2: 
            cpu->a = bus_read(0xFF00 + cpu->c);
            return 8;

        case 0x02: bus_write(cpu->bc, cpu->a); return 8; 
        case 0x12: bus_write(cpu->de, cpu->a); return 8; 
        case 0x0A: cpu->a = bus_read(cpu->bc); return 8; 

        
        case 0x76: // HALT
            cpu->halted = true;
            return 4;

        case 0x40 ... 0x75:
        case 0x77 ... 0x7F: {
            uint8_t dst = (opcode >> 3) & 0x07;
            uint8_t src = opcode & 0x07;
            reg_write(cpu, dst, reg_read(cpu, src));
            return (dst == 6 || src == 6) ? 8 : 4;
        }

        
        case 0x80 ... 0xBF: {
            uint8_t op = (opcode >> 3) & 0x07;
            uint8_t src = opcode & 0x07;
            uint8_t val = reg_read(cpu, src);
            switch (op) {
                case 0: alu_add(cpu, val, false); break; // ADD A, r
                case 1: alu_add(cpu, val, true);  break; // ADC A, r
                case 2: alu_sub(cpu, val, false); break; // SUB r
                case 3: alu_sub(cpu, val, true);  break; // SBC A, r
                case 4: // AND r
                    cpu->a &= val;
                    cpu->f = (cpu->a == 0) ? (FLAG_Z | FLAG_H) : FLAG_H;
                    break;
                case 5: // XOR r
                    cpu->a ^= val;
                    cpu->f = (cpu->a == 0) ? FLAG_Z : 0;
                    break;
                case 6: // OR r
                    cpu->a |= val;
                    cpu->f = (cpu->a == 0) ? FLAG_Z : 0;
                    break;
                case 7: { // CP r
                    uint8_t saved_a = cpu->a;
                    alu_sub(cpu, val, false);
                    cpu->a = saved_a;
                    break;
                }
            }
            return (src == 6) ? 8 : 4;
        }

        
        case 0xC6: alu_add(cpu, bus_read(cpu->pc++), false); return 8; // ADD A
        case 0xCE: alu_add(cpu, bus_read(cpu->pc++), true);  return 8; // ADC A
        case 0xD6: alu_sub(cpu, bus_read(cpu->pc++), false); return 8; // SUB 
        case 0xDE: alu_sub(cpu, bus_read(cpu->pc++), true);  return 8; // SBC A
        case 0xE6: // AND 
            cpu->a &= bus_read(cpu->pc++);
            cpu->f = (cpu->a == 0) ? (FLAG_Z | FLAG_H) : FLAG_H;
            return 8;
        case 0xEE: // XOR 
            cpu->a ^= bus_read(cpu->pc++);
            cpu->f = (cpu->a == 0) ? FLAG_Z : 0;
            return 8;
        case 0xF6: // OR 
            cpu->a |= bus_read(cpu->pc++);
            cpu->f = (cpu->a == 0) ? FLAG_Z : 0;
            return 8;

        
        case 0xC0: 
            if (!get_flag(cpu, FLAG_Z)) { cpu->pc = bus_read16(cpu->sp); cpu->sp += 2; return 20; }
            return 8;
        case 0xC8: 
            if (get_flag(cpu, FLAG_Z))  { cpu->pc = bus_read16(cpu->sp); cpu->sp += 2; return 20; }
            return 8;
        case 0xD0: 
            if (!get_flag(cpu, FLAG_C)) { cpu->pc = bus_read16(cpu->sp); cpu->sp += 2; return 20; }
            return 8;
        case 0xD8: 
            if (get_flag(cpu, FLAG_C))  { cpu->pc = bus_read16(cpu->sp); cpu->sp += 2; return 20; }
            return 8;

        case 0xE9: 
            cpu->pc = cpu->hl;
            return 4;

        case 0xC7: case 0xCF: case 0xD7: case 0xDF:
        case 0xE7: case 0xEF: case 0xF7: case 0xFF: { 
            cpu->sp -= 2;
            bus_write16(cpu->sp, cpu->pc);
            cpu->pc = opcode & 0x38;
            return 16;
        }

        default:
            printf("[CPU] Unimplemented opcode 0x%02X at PC=0x%04X\n", opcode, orig_pc);
            printf("      AF:%04X BC:%04X DE:%04X HL:%04X SP:%04X\n",
                   cpu->af, cpu->bc, cpu->de, cpu->hl, cpu->sp);
            exit(1);
    }
}