// Runs two versions of the machine side by side and compares them at every
// instruction: the cycle it started on, the 6502's registers and its interrupt
// line. What the machine has sent, all of RAM and the picture are compared every
// so often. See lockstep.sh.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    void (*start)(void); uint32_t (*run)(uint32_t); void (*key)(uint8_t); void (*stick)(uint8_t); void (*serial)(int);
    void (*poke)(uint16_t, uint8_t); void (*jump)(uint16_t); 
    void (*state)(uint32_t *, uint64_t *, uint32_t *); const char *(*was)(uint64_t);
    const uint8_t *(*ram)(void); const uint8_t *(*vram)(void); const uint8_t *(*vregs)(void);
} side_t;

static side_t old, new;
static uint64_t cycles, instructions, runs;

static void load(side_t *s, const char *path) {
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) { printf("%s\n", dlerror()); exit(2); }
#define GET(f) *(void **) &s->f = dlsym(h, "side_" #f); if (!s->f) { printf("no side_" #f "\n"); exit(2); }
    GET(start) GET(run) GET(key) GET(stick) GET(serial) GET(poke) GET(jump) GET(state) GET(was) GET(ram) GET(vram) GET(vregs)
}

static void differ(const char *what) {
    printf("lockstep: %s differs after %llu cycles\n", what, (unsigned long long) cycles);
    for (uint64_t n = instructions > 4000 ? instructions - 4000 : 0; n < instructions + 8; n++) {
        char a[96], b[96];
        snprintf(a, sizeof(a), "%s", old.was(n)); snprintf(b, sizeof(b), "%s", new.was(n));
        if (*a && *b && strcmp(a, b)) { printf("  old %s\n  new %s\n", a, b); break; }
    }
    exit(1);
}
static void compare_memory(void) {
    if (memcmp(old.ram(), new.ram(), 0x8000)) differ("RAM");
    if (memcmp(old.vram(), new.vram(), 0x4000) || memcmp(old.vregs(), new.vregs(), 8)) differ("the picture");
}
// Up to `batch` cycles at a time. The new machine decides for itself, within a
// batch, when to look at its cards.
static void run(uint64_t n, uint32_t batch) {
    for (uint64_t end = cycles + n; cycles < end;) {
        uint32_t ran = new.run(batch);
        old.run(ran);
        cycles += ran;
        uint32_t a, b, as, bs; uint64_t ai, bi;
        old.state(&a, &ai, &as); new.state(&b, &bi, &bs);
        instructions = ai;
        if (a != b || ai != bi) differ("the 6502");
        if (as != bs) differ("what was sent");
        if ((++runs & 0xFFF) == 0) compare_memory();
    }
    compare_memory();
}

static uint32_t seed = 1;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }
static void poke(uint16_t a, uint8_t v) { old.poke(a, v); new.poke(a, v); }

static void type(const char *t, uint32_t batch) {
    for (; *t; t++) { old.key((uint8_t) *t); new.key((uint8_t) *t); run(30000, batch); }
}

// A page or two of code that does little but read and write the cards, with
// whatever comes to hand, ending in a jump back to its start.
static void random_program(void) {
    static const uint8_t store[] = {0x8D, 0x8E, 0x8C}, load_[] = {0xAD, 0xAE, 0xAC, 0x2C, 0xCD};
    static const uint8_t other[] = {0xEA, 0xE8, 0xC8, 0xCA, 0x88, 0x0A, 0x18, 0x38, 0x58, 0x58, 0x78, 0x48, 0x68, 0x1A};
    uint16_t p = 0x4000;
#define OP(v) poke(p++, (uint8_t) (v))
    OP(0x58);
    while (p < 0x4200) {
        uint16_t card;
        switch (rnd(8)) {
            case 0: case 1: case 2: card = (uint16_t) (0x9400 + rnd(16)); break;     // the VIA, mostly its timers
            case 3: card = (uint16_t) (0x9404 + rnd(8)); break;
            case 4: card = (uint16_t) (0x9800 + (rnd(2) ? 0x0E + rnd(5) : 0x1B)); break; // voice 3 and OSC3
            case 5: card = (uint16_t) (0x9C00 + rnd(2)); break;                      // the VDP
            case 6: card = (uint16_t) (0x9000 + rnd(4)); break;                      // the 6551
            default: card = (uint16_t) (0x8000 + rnd(0x3FF)); break;                 // the RAM card
        }
        switch (rnd(9)) {
            case 0: case 1: OP(0xA9); OP(rnd(3) ? rnd(256) : rnd(4)); OP(store[rnd(3)]); OP(card); OP(card >> 8); break;
            case 2: case 3: OP(load_[rnd(5)]); OP(card); OP(card >> 8); OP(0x9D); OP(0x00); OP(0x50); OP(0xE8); break;
            case 4: OP(rnd(2) ? 0xEE : 0xCE); OP(card); OP(card >> 8); break;      // two accesses in one
            case 5: OP(0xA2); OP(1 + rnd(200)); OP(0xCA); OP(0xD0); OP(0xFD); break; // wait
            case 7: // the VDP's frame interrupt, on more often than off
                if (rnd(6)) { OP(other[rnd(sizeof(other))]); break; }
                OP(0xAD); OP(0x01); OP(0x9C);
                OP(0xA9); OP(rnd(4) ? 0xE0 : 0xC0); OP(0x8D); OP(0x01); OP(0x9C); OP(0xA9); OP(0x81); OP(0x8D); OP(0x01); OP(0x9C); break;
            case 6: OP(0xA9); OP(0x80 | rnd(128)); OP(0x8D); OP(0x0E); OP(0x94); break; // allow the VIA's interrupts
            default: OP(other[rnd(sizeof(other))]); break;
        }
    }
    OP(0x4C); OP(0x00); OP(0x40);

    // An interrupt handler that clears what it finds, mostly, and keeps it.
    static const uint16_t clears[] = {0x9404, 0x9408, 0x9C01, 0x9001, 0x9000, 0x9400};
    p = 0x4800;
    OP(0x48);
    for (unsigned i = 0; i < 6; i++) if (rnd(8)) { OP(0xAD); OP(clears[i]); OP(clears[i] >> 8); OP(0x9D); OP(0x00); OP(0x51 + i); }
    OP(0xE8); OP(0x68); OP(0x40);
    poke(0x0300, 0x00); poke(0x0301, 0x48);
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    load(&old, argv[1]); load(&new, argv[2]);
    if (argc > 3) seed = (uint32_t) atoi(argv[3]) * 2654435761u | 1;

    old.start(); new.start();
    run(4000000, 256);
    type("\r", 256);
    run(3000000, 256);
    type("PRINT 6*7\rFOR I=1 TO 50:A=JOY(1):PRINT I;A:NEXT\r", 256);
    type("SOUND 1,440,20\r10 PRINT RND(1);TIME:GOTO 10\rRUN\r", 256);
    for (int i = 0; i < 40; i++) {
        uint8_t stick = (uint8_t) rnd(256); old.stick(stick); new.stick(stick);
        if (i & 1) { int c = 'A' + (int) rnd(26); old.serial(c); new.serial(c); }
        run(25000, i & 2 ? 256 : 2048);
    }
    for (int i = 0; i < 1000; i++) {
        random_program();
        old.jump(0x4000); new.jump(0x4000);
        for (int j = 0; j < 10; j++) {
            if (rnd(2)) { uint8_t k = (uint8_t) rnd(128); old.key(k); new.key(k); }
            if (rnd(2)) { int c = (int) rnd(256); old.serial(c); new.serial(c); }
            run(1 + rnd(4000), rnd(8) ? 1 + rnd(3000) : 1);
        }
    }
    printf("lockstep: the same through %llu instructions, %llu cycles\n", (unsigned long long) instructions, (unsigned long long) cycles);
    return 0;
}
