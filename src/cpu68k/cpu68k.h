/* The Thumb-2 68000 core (make CPU68K=1, the default on the device): same
 * state (m68k), same memory_map and same m68k_* API as Musashi, which still
 * runs the opcodes the assembly does not cover. */
#ifndef CPU68K_H
#define CPU68K_H

#include <stdint.h>

/* Builds the jump table in jt (65536 entries) and gives the assembly its
 * page maps (read, write and fetch; filled by cpu68k_set_page). */
void cpu68k_init(const void **jt, uintptr_t (*maps)[256]);
/* One 64 KB bank, by host address: data, for reads and (wr) writes, and code,
 * for instruction fetches. NULL: data goes through memory_map's handlers;
 * there is no code. After the banks: cpu68k_idle_update(). */
void cpu68k_set_page(int bank, const unsigned char *data, const unsigned char *code, int wr);
void cpu68k_idle_update(void);
void cpu68k_run(unsigned int cycles);      /* m68k_run */
unsigned cpu68k_op_cycles(unsigned op);    /* an opcode's, as in Musashi's table */

extern unsigned int cpu68k_fallbacks;      /* opcodes that went to Musashi */

#endif
