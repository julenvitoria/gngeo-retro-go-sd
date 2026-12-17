/*
 * C side of the Thumb-2 68000 core (cpu68k_gen.S, made by gen68k.py), from
 * github.com/julenvitoria/cpu68k-thumb2, on this core's Musashi.
 *
 * The assembly keeps the 68000 PC as a host pointer and the flags in the ARM
 * APSR; everything else lives in Musashi's state (m68k), so savestates,
 * Musashi's own handlers (the opcodes the assembly does not cover: see
 * cpu68k_fallback in m68kcpu.c) and the bus handlers work unchanged.
 */
#define m68ki_cpu m68k
#define MUL (1)
#include "m68kconf.h"
#include "m68kcpu.h"
#include <stdint.h>
#include "cpu68k.h"
#include "neo_idle.h"

extern const void *const cpu68k_handlers[];     /* cpu68k_gen.S */
extern const unsigned short cpu68k_rle[];       /* cpu68k_table.c */
extern const unsigned int cpu68k_rle_count;
extern void cpu68k_exec(void);                  /* cpu68k_gen.S */

/* Entry 0 of the jump table is h_zero, which tells opcode 0000 (whose
 * handler is cpu68k_op0) from the end of the run. */
const void **cpu68k_jt;
const void *cpu68k_op0;

#define MAPS ((uintptr_t (*)[256])m68k.asm_maps)

/* The jump table (cold: once, at start-up; its run-length source and the
 * list of handlers are in the flash sidecar with it). */
#ifndef HOST_BUILD
__attribute__((section(".neo_flash"), noinline))
#endif
void cpu68k_init(const void **jt, uintptr_t (*maps)[256])
{
    unsigned op = 0;
    for (unsigned i = 0; i < cpu68k_rle_count; i++) {
        unsigned n = (cpu68k_rle[i] >> 11) + 1, h = cpu68k_rle[i] & 0x7ff;
        while (n--)
            jt[op++] = cpu68k_handlers[h];
    }
    cpu68k_op0 = jt[0];
    jt[0] = cpu68k_handlers[1];                 /* handler 1 = h_zero */
    cpu68k_jt = jt;
    m68k.asm_maps = maps;
    m68k.asm_idle = 1;
}

/* The cycles Musashi's table has for an opcode: they are in the halfword
 * before its handler. For neo_idle.c. */
unsigned cpu68k_op_cycles(unsigned op)
{
    uintptr_t h = (uintptr_t)(op ? cpu68k_jt[op] : cpu68k_op0) & ~(uintptr_t)1;
    return ((const unsigned short *)h)[-1];
}

/* Code in a bank without memory: the open bus of memory.c, a Line F opcode. */
const unsigned short cpu68k_nofetch[2] = { 0xF0F0, 0xF0F0 };

/* A map entry is host base - (bank << 16), so that host = entry + (address &
 * 0xFFFFFF); 0 = through the memory_map handlers (fetch: no memory there). */
void cpu68k_set_page(int bank, const unsigned char *data, const unsigned char *code, int wr)
{
    uintptr_t off = (uintptr_t)bank << 16;
    MAPS[0][bank] = data ? (uintptr_t)data - off : 0;
    MAPS[1][bank] = data && wr ? (uintptr_t)data - off : 0;
    MAPS[2][bank] = code ? (uintptr_t)code - off : 0;
}

/* ---- called from the assembly: memory through the handlers ---- */

unsigned cpu68k_read8(unsigned a)
{
    const cpu_memory_map *m = &m68k.memory_map[(a >> 16) & 0xff];
    if (m->read8)
        return m->read8(a & 0xffffff);
    return m->base[(a ^ 1) & 0xffff];
}

unsigned cpu68k_read16(unsigned a)
{
    const cpu_memory_map *m = &m68k.memory_map[(a >> 16) & 0xff];
    if (m->read16)
        return m->read16(a & 0xffffff);
    return *(uint16 *)(m->base + (a & 0xffff));
}

unsigned cpu68k_read32(unsigned a)
{
    unsigned hi = cpu68k_read16(a);
    return (hi << 16) | cpu68k_read16(a + 2);
}

void cpu68k_write8(unsigned a, unsigned v)
{
    const cpu_memory_map *m = &m68k.memory_map[(a >> 16) & 0xff];
    if (m->write8)
        m->write8(a & 0xffffff, v & 0xff);
    else
        m->base[(a ^ 1) & 0xffff] = (unsigned char)v;
}

void cpu68k_write16(unsigned a, unsigned v)
{
    const cpu_memory_map *m = &m68k.memory_map[(a >> 16) & 0xff];
    if (m->write16)
        m->write16(a & 0xffffff, v & 0xffff);
    else
        *(uint16 *)(m->base + (a & 0xffff)) = (uint16)v;
}

void cpu68k_write32(unsigned a, unsigned v)
{
    cpu68k_write16(a, v >> 16);
    cpu68k_write16(a + 2, v & 0xffff);
}

/* MOVE.L and MOVEM.L to -(An): the low word goes out first */
void cpu68k_write32lo(unsigned a, unsigned v)
{
    cpu68k_write16(a + 2, v & 0xffff);
    cpu68k_write16(a, v >> 16);
}

/* ---- the run loop: the shape of Musashi's m68k_run ---- */

/* The wait loop neo_idle.c has armed, for the assembly: the host address of
 * its head (its taken backward branches compare their target with it), or an
 * odd value. After a change of the head or of the pages. */
void cpu68k_idle_update(void)
{
#if NEO_IDLE_SKIP
    unsigned h = neo_idle_head;
    if (h != NEO_IDLE_NONE) {
        m68k.asm_idle = MAPS[2][(h >> 16) & 0xff] + h;
        return;
    }
#endif
    m68k.asm_idle = 1;
}

void cpu68k_run(unsigned int cycles)
{
    if (m68k.cycles >= cycles)
        return;
    m68ki_check_interrupts();
    if (CPU_STOPPED) {
        m68k.cycles = cycles;
        return;
    }
    cpu68k_idle_update();
    m68ki_set_address_error_trap()
    while (m68k.cycles < cycles) {
        /* (an instruction that lets an interrupt in ends the assembly's run) */
        m68k.cycle_end = cycles;
        cpu68k_exec();
        if (CPU_STOPPED) {
            m68k.cycles = cycles;
            break;
        }
        m68ki_check_interrupts();
    }
    m68k.cycle_end = cycles;
}
