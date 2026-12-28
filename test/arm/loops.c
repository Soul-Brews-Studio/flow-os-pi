// The loops that exist twice (src/core/loops.h) give the same bits: whole pictures, and products for random weights in many shapes
#include "../../src/core/ears-in.h"
#include "../../src/core/flow.h"
#include "../../src/core/loops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t dice = 1;
static int32_t roll(void) { return (int32_t)(dice = dice * 1664525 + 1013904223); }
static uint64_t ticks(void)                                    // us
{
    uint64_t t, rate;
    __asm__ volatile("isb; mrs %0, cntvct_el0; mrs %1, cntfrq_el0" : "=r"(t), "=r"(rate));
    return t * 1000 / (rate / 1000);
}

static int pictures(int width, int height)
{
    unsigned char spectrum[256];
    for (int i = 0; i < 256; i++) spectrum[i] = (unsigned char)(i * 37);
    uint32_t *to = malloc((size_t)width * (size_t)height * 4);
    struct flow *f = flow_start(aligned_alloc(64, (flow_size(width, height) + 63) / 64 * 64), width, height);
    int n = 0, wrong = 0;
    for (int cell = 2; cell <= 8; cell *= 2)
        for (int i = 0; i < 12; i++, n++) {
            const struct flow_look l = { .time = (float)i * 7.7f, .level = (float)(i % 4) * .3f, .peak = (float)(i % 3) * .4f, .bass = (float)(i % 5) * .2f,
                .voice = (float)(i % 2) * .8f, .flip = (float)(i % 3) * .5f, .box = (float)(i % 3) * .5f, .power = i % 4 == 3 ? .6f : 0, .spectrum = spectrum,
                .rest = .3f, .breath = .4f };
            uint64_t sum[2];
            flow_quality(f, cell);
            for (int way = 0; way < 2; way++) {
                flow_way(way);
                memset(to, 0xaa, (size_t)width * (size_t)height * 4);
                flow_one(f, &l, to, (size_t)width * 4);
                sum[way] = 14695981039346656037u;              // FNV-1a, a pixel at a time
                for (int k = 0; k < width * height; k++) sum[way] = (sum[way] ^ to[k]) * 1099511628211u;
            }
            wrong += sum[0] != sum[1];
            if (i == 7) printf("        %d x %d, soft parts of %d, look %d: checksum %016lx and %016lx\n", width, height, cell, i, sum[0], sum[1]);
        }
    printf("%s %d pictures of %d x %d are the same with both loops for the dots\n", wrong ? "FAILED " : "ok     ", n, width, height);
    return wrong;
}

#define APART __attribute__((aligned(64)))
static int products(void)
{
    static uint8_t values[2048 * 32 * 4] APART;
    static float x[2048] APART, f[24 * 2048] APART, y[2][24 * 64] APART, scale[64] APART, offset[64] APART, room[BAND * PART] APART, frame_scale[24] APART;
    static int8_t q[24 * 2048] APART;
    static int32_t zero[24] APART, sum[24] APART, sums[128] APART;
    static const char *const name[] = { "floats", "whole numbers", "halves" };
    int wrong = 0;
    for (int way = 0; way < 3; way++) {
        int n = 0, bad = 0;
        for (int cols = 32; cols <= 2048; cols += cols < 256 ? 32 : 256)
            for (int frames = 1; frames <= 24; frames += frames < 9 ? 1 : 5, n++) {
                const int rows = 32;
                for (int i = 0; i < rows * cols; i++) {
                    if (way == FLOATS) ((float *)(void *)values)[i] = (float)roll() / 2147483648.0f;
                    else values[i] = (uint8_t)(int8_t)(roll() / (way == HALVES ? 34087042 : 16909321));
                }
                if (way == WHOLE) values[0] = 127;
                for (int r = 0; r < rows; r++) scale[r] = (float)roll() / 2147483648.0f, offset[r] = (float)roll() / 2147483648.0f;
                struct matrix m = { .values = values, .scale = scale, .offset = offset, .rows = rows, .cols = cols, .wide = cols, .format = way == FLOATS ? F32 : I8,
                                    .pack = way == FLOATS ? 8 : 4, .deep = way == FLOATS ? 1 : 32, .group = way == FLOATS ? 0 : cols };
                matrix_look(&m, sums);
                bad += (int)m.way != way;
                const struct input in = { frames, 2048, f, q, frame_scale, zero, sum };
                for (int t = 0; t < frames; t++) {
                    for (int c = 0; c < cols; c++) x[c] = (float)roll() / 2147483648.0f * (float)(t + 1);
                    feed(&m, &in, t, x);
                }
                for (int k = 0; k < 2; k++) {
                    math_way(way, k);
                    memset(y[k], 0xaa, sizeof y[k]);
                    multiply(&m, &in, y[k], 64, 0, rows, room);
                }
                bad += memcmp(y[0], y[1], sizeof y[0]) != 0;
            }
        printf("%s %d products with %s are the same with both loops\n", bad ? "FAILED " : "ok     ", n, name[way]);
        wrong += bad;
    }
    return wrong;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int wrong = products() + pictures(1280, 720) + pictures(808, 480) + pictures(1366, 400);           // 101 and 171 blocks: one is left over
    struct race r[MATH_RACES + 1];
    void *room = aligned_alloc(64, (flow_race_size() + math_race_size() + 63) / 64 * 64);
    flow_race(r + MATH_RACES, room, ticks);
    math_race(r, room, ticks);
    for (int i = 0; i <= MATH_RACES; i++) {
        printf("%s %s: %u us and %u us here, takes the %s one\n", r[i].same ? "ok     " : "FAILED ", r[i].name, r[i].us[0], r[i].us[1], r[i].way ? "new" : "old");
        wrong += !r[i].same;
    }
    return wrong != 0;
}
