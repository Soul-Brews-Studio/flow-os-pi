// Some loops exist twice: as they always were, and in an order of instructions for a Cortex-A53 (loops-a53.h, for the processor of a Pi 3). Both give the same
// bits. Nobody can say from a table which one is faster on the machine at hand: a Cortex-A72 sorts instructions itself, and QEMU is slow with vectors. So the
// machine tries both at its start, on a small piece of real work.
#ifndef LOOPS_H
#define LOOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

struct race { const char *name; uint32_t us[2]; bool same; int way; };     // the best time of each; same results; way 0: as always, 1: the new one
typedef uint64_t race_clock(void);                             // in us
enum { RACES = 6, CLEARLY = 85 };                              // so many tries for each. The new one has to come out with this many percent of the time

static inline void race(struct race *r, void (*run)(void *context, int way), void *context, race_clock *clock)
{
    r->us[0] = r->us[1] = UINT32_MAX;
    for (int i = 0; i < 2 * RACES; i++) {                      // in turns: then a clock that gets faster meanwhile, or an interrupt, favours nobody
        const uint64_t start = clock();
        run(context, i & 1);
        const uint32_t us = (uint32_t)(clock() - start);
        if (us < r->us[i & 1]) r->us[i & 1] = us;
    }
}
static inline int race_won(struct race *r, bool same)          // which way it is from now on
{
    r->same = same;
    return r->way = same && (uint64_t)r->us[1] * 100 < (uint64_t)r->us[0] * CLEARLY;
}

// flow.c: the last step of a picture, from colours with 12 bits to pixels. room: that many bytes, at a multiple of 64. Before anything is drawn
size_t flow_race_size(void);
void flow_race(struct race *r, void *room, race_clock *clock);
void flow_way(int way);                                        // this one from now on; at any time, as no bit changes

// ears-math.c: the products of the speech model, with floats, with whole numbers and with halves of the multiplications
enum { MATH_RACES = 3 };
size_t math_race_size(void);
void math_race(struct race r[MATH_RACES], void *room, race_clock *clock);
void math_way(int which, int way);

#ifdef __cplusplus
}
#endif
#endif
