/* 68000 execution through the Musashi core (MIT licence, Karl Stenerud).
 * Two CPUs share the single Musashi instance through context switching.
 * The static recompiler (tools/recomp68k.py -> build/gen/*.c) hooks in here:
 * when a recompiled block exists for the current PC it is run instead of
 * the interpreter, see cpu68k_recomp.c.
 */
#include "lw.h"
#include "m68k.h"
#include "m68kcpu.h"
#include "m68kops.h"
#include <stdlib.h>
#include <string.h>

u16 lw_m68k_read16(int cpu, u32 a);
u8  lw_m68k_read8(int cpu, u32 a);
void lw_m68k_write16(int cpu, u32 a, u16 d);
void lw_m68k_write8(int cpu, u32 a, u8 d);
void lw_irq_acked(int cpu, int level);
int  lw_irq_level(int cpu);

static int running = -1;     /* cpu whose context is live in Musashi, -1 none */
static int loaded = -1;
static bool rehearsal;       /* 16:9: reads and writes go to wide.c's copy of the memory */

static void ctx_switch(int cpu)
{
    if (loaded == cpu) return;
    if (loaded >= 0) m68k_get_context(g_lw->m68k_ctx[loaded]);
    m68k_set_context(g_lw->m68k_ctx[cpu]);
    loaded = cpu;
}

unsigned int m68k_read_memory_8(unsigned int a)
{
    if (rehearsal) return (lw_wide_read(a) >> (a & 1 ? 0 : 8)) & 0xff;
    return lw_m68k_read8(running < 0 ? loaded : running, a);
}
unsigned int m68k_read_memory_16(unsigned int a) { return rehearsal ? lw_wide_read(a) : lw_m68k_read16(running < 0 ? loaded : running, a); }
unsigned int m68k_read_memory_32(unsigned int a) { u32 hi = m68k_read_memory_16(a); return hi << 16 | m68k_read_memory_16(a + 2); }
void m68k_write_memory_8(unsigned int a, unsigned int d)
{
    if (rehearsal) lw_wide_write(a, (u16)((d & 0xff) * 0x101), a & 1 ? 0x00ff : 0xff00);
    else lw_m68k_write8(running < 0 ? loaded : running, a, (u8)d);
}
void m68k_write_memory_16(unsigned int a, unsigned int d)
{
    if (rehearsal) lw_wide_write(a, (u16)d, 0xffff);
    else lw_m68k_write16(running < 0 ? loaded : running, a, (u16)d);
}
void m68k_write_memory_32(unsigned int a, unsigned int d) { m68k_write_memory_16(a, d >> 16); m68k_write_memory_16(a + 2, d); }
unsigned int m68k_read_disassembler_8(unsigned int a)  { return m68k_read_memory_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }

int lw_m68k_int_ack(int level)
{
    int c = running < 0 ? loaded : running;
    /* The game's raster interrupt (sub CPU, level 2, $18b8) overwrites A6 without saving it, and its road routine keeps a
       jump address in A6 for two instructions: $218a lea, $218e nop, $2190 jmp.  An interrupt between them sends the CPU
       into RAM, and road and scenery stay frozen under "ILGL ERR" (it loops at $286a).  So return to the lea, which sets
       A6 again and does nothing else, as if the interrupt had come just before it. */
    if (c == 1 && level == 2 && (REG_PC == 0x218e || REG_PC == 0x2190)) REG_PC = 0x218a;
    lw_irq_acked(c, level);
    CPU_INT_LEVEL = (u32)lw_irq_level(c) << 8;
    return M68K_INT_ACK_AUTOVECTOR;
}

void lw_cpu68k_irq_changed(int cpu)
{
    if (cpu == running) {
        m68k_set_irq((unsigned)lw_irq_level(cpu));
    }
}

void lw_cpu68k_init(void)
{
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    for (int i = 0; i < 2; i++) {
        g_lw->m68k_ctx[i] = calloc(1, m68k_context_size());
        m68k_get_context(g_lw->m68k_ctx[i]);
    }
    loaded = -1;
}

void lw_cpu68k_reset(int cpu)
{
    int prev_running = running;
    int prev_loaded = loaded;
    ctx_switch(cpu);
    running = cpu;
    m68k_pulse_reset();
    running = prev_running;
    if (prev_running >= 0 && prev_running != cpu) ctx_switch(prev_running);
    else if (prev_loaded >= 0 && prev_running < 0) { /* leave the reset cpu loaded */ }
}

extern int lw_recomp_execute(int cpu, int cycles);   /* cpu68k_recomp.c */

int lw_cpu68k_run(int cpu, int cycles)
{
    ctx_switch(cpu);
    running = cpu;
    g_lw->cur_cpu = cpu;
    m68k_set_irq((unsigned)lw_irq_level(cpu));
    g_lw->end_slice_req = false;
    int done = lw_recomp_execute(cpu, cycles);
    running = -1;
    return done;
}

u32 lw_cpu68k_pc(int cpu)
{
    ctx_switch(cpu);
    return m68k_get_reg(NULL, M68K_REG_PC);
}

/* plain interpreter path, used when no recompiled code covers the PC */
int lw_interp_execute(int cycles)
{
    return m68k_execute(cycles);
}

void lw_cpu68k_yield(void)
{
    if (running >= 0) m68k_end_timeslice();
}

/* 16:9: run the subroutine this CPU is about to start, to its end, on wide.c's copy of the memory.  The CPU then
   stands where it was, and no time has passed for it */
void lw_cpu68k_rehearse(void)
{
    static m68ki_cpu_core now; int cycles = GET_CYCLES();
    now = m68ki_cpu;
    rehearsal = true; CPU_INT_LEVEL = 0;
    u32 sp = REG_A[7] + 4, back = m68k_read_memory_32(REG_A[7]);
    for (int n = 0; n < 1000000 && (REG_PC != back || REG_A[7] != sp); n++) {
        REG_PPC = REG_PC;
        REG_IR = m68ki_read_imm_16();
        m68ki_instruction_jump_table[REG_IR]();
    }
    rehearsal = false;
    m68ki_cpu = now; SET_CYCLES(cycles);
}

#include <stdio.h>
void lw_cpu68k_dump(int cpu)
{
    ctx_switch(cpu);
    printf("cpu%d PC=%06x SR=%04x D0-7:", cpu, m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
    for (int i = 0; i < 8; i++) printf(" %08x", m68k_get_reg(NULL, M68K_REG_D0 + i));
    printf("\n      A0-7:");
    for (int i = 0; i < 8; i++) printf(" %08x", m68k_get_reg(NULL, M68K_REG_A0 + i));
    printf("\n");
}

/* PC, SR and a checksum of D0-D7/A0-A7 for state comparisons */
void lw_cpu68k_regs(int cpu, u32 *out)
{
    ctx_switch(cpu);
    out[0] = m68k_get_reg(NULL, M68K_REG_PC);
    u32 h = m68k_get_reg(NULL, M68K_REG_SR);
    for (int i = 0; i < 16; i++) h = h * 31 + m68k_get_reg(NULL, M68K_REG_D0 + i);
    out[1] = h;
    out[2] = 0;
}

/* save states: the register file part of each Musashi context (the tail of the
   struct holds host pointers, which are never saved) */
#include <stddef.h>
void lw_cpu68k_state(lw_ser *s)
{
    if (loaded >= 0) m68k_get_context(g_lw->m68k_ctx[loaded]);
    size_t n = offsetof(m68ki_cpu_core, cyc_instruction);
    for (int c = 0; c < 2; c++) lw_ser_bytes(s, g_lw->m68k_ctx[c], n);
    if (!s->saving && loaded >= 0) m68k_set_context(g_lw->m68k_ctx[loaded]);
}
