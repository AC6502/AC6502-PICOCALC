// One of the two machines lockstep.c compares, built as a library of its own:
// the machine's sources from one version of the firmware, and a way in to them.
// machine.c is included rather than compiled beside this, to reach the 6502.
#include "host.h"

#include "gpio.h"
#include "sound.h"
#include "storage.h"
#include "video.h"

#include "vrEmu6502/vrEmu6502.h"

// Everything the 6502 is at the start of each instruction, and when, goes into a
// running checksum. That is how the two machines are compared through a long
// run without stopping either, which would have it look at its cards.
static uint32_t trace, trace_cycle;
static uint64_t trace_count;
#define TRACE_LAST 4096
static struct { uint32_t cycle; uint16_t pc; uint8_t a, x, y, sp, flags, irq; } trace_log[TRACE_LAST];

static void trace_start(VrEmu6502 *c) {
    uint16_t pc = vrEmu6502GetPC(c);
    uint8_t a = vrEmu6502GetAcc(c), x = vrEmu6502GetX(c), y = vrEmu6502GetY(c);
    uint8_t sp = vrEmu6502GetStackPointer(c), flags = vrEmu6502GetStatus(c), irq = *vrEmu6502Int(c) == IntRequested;
    uint32_t parts[] = {trace_cycle, pc, a | x << 8 | y << 16, sp | flags << 8 | irq << 16};
    for (int i = 0; i < 4; i++) trace = (trace ^ parts[i]) * 16777619u + 1;
    int at = trace_count++ % TRACE_LAST;
    trace_log[at].cycle = trace_cycle; trace_log[at].pc = pc; trace_log[at].a = a; trace_log[at].x = x;
    trace_log[at].y = y; trace_log[at].sp = sp; trace_log[at].flags = flags; trace_log[at].irq = irq;
}
static void traced_tick(VrEmu6502 *c) {
    if (vrEmu6502GetOpcodeCycle(c) == 0) trace_start(c);
    vrEmu6502Tick(c); trace_cycle++;
}
static uint8_t traced_instruction(VrEmu6502 *c) {
    trace_start(c);
    uint8_t n = vrEmu6502InstCycle(c); trace_cycle += n;
    return n;
}
#define vrEmu6502Tick traced_tick
#define vrEmu6502InstCycle traced_instruction
#include "machine.c"
#undef vrEmu6502Tick
#undef vrEmu6502InstCycle

void side_start(void) { storage_init(); machine_init(); machine_reset(true); }

// At least one cycle; returns how many. The machine of v1.2.0 and before runs
// exactly the cycles it is asked for, and returns nothing.
#ifdef SIDE_OLD
uint32_t side_run(uint32_t cycles) { machine_run(cycles); ticks += cycles; return cycles; }
#else
uint32_t side_run(uint32_t cycles) { uint32_t n = machine_run(cycles); ticks += n; return n; }
#endif

void side_key(uint8_t c) { gpio_key_press(c); }
void side_stick(uint8_t b) { gpio_joystick1_set(b); }
void side_serial(int c) { serial_in = c; }
void side_poke(uint16_t a, uint8_t v) { ram[a] = v; }
void side_jump(uint16_t a) { vrEmu6502SetPC(cpu, a); }

void side_state(uint32_t *checksum, uint64_t *instructions, uint32_t *sent) {
    *checksum = trace; *instructions = trace_count; *sent = serial_out;
}
// The instruction `n` from the start, as text, if it is still held.
const char *side_was(uint64_t n) {
    static char line[96];
    if (n >= trace_count || trace_count - n > TRACE_LAST) return "";
    int i = n % TRACE_LAST;
    snprintf(line, sizeof(line), "cycle %u pc %04X a %02X x %02X y %02X sp %02X p %02X irq %d", trace_log[i].cycle,
             trace_log[i].pc, trace_log[i].a, trace_log[i].x, trace_log[i].y, trace_log[i].sp, trace_log[i].flags, trace_log[i].irq);
    return line;
}
const uint8_t *side_ram(void) { return ram; }
const uint8_t *side_vram(void) { return video_snapshot_vram(); }
const uint8_t *side_vregs(void) { return video_snapshot_registers(); }
