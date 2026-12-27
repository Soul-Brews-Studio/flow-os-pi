// The monitor. Its connector belongs to the firmware, which gives us memory and shows what is in it: a page. There are three of them,
// so that nobody sees half of a picture: one is on the monitor, one is on its way there, and one gets drawn.
#include "pi.h"
#include <circle/armv8mmu.h>
#include <circle/bcmpropertytags.h>
#include <circle/translationtable64.h>
#include <string.h>

struct screen screen;
static uintptr_t memory;                                       // of the pages, one after the other

static bool ask(int w, int h, int pages)
{
    uint32_t m[] = {                                           // each question: its number, room for the answer, length; values
        0x48003, 8, 8, (uint32_t)w, (uint32_t)h,               //  0: the size of the picture
        0x48004, 8, 8, (uint32_t)w, (uint32_t)(h * pages),     //  5: and of its memory
        0x48009, 8, 8, 0, 0,                                   // 10: starting in the corner
        0x48005, 4, 4, 32,                                     // 15: bits of a pixel
        0x48006, 4, 4, 0,                                      // 19: blue in the lowest byte: 0x00RRGGBB
        0x48007, 4, 4, 2,                                      // 23: the highest byte means nothing
        0x40001, 8, 4, 4096, 0,                                // 27: where its memory is, and how much
        0x40008, 4, 0, 0,                                      // 32: the pitch
    };
    CBcmPropertyTags firmware;
    if (!firmware.GetTags(m, sizeof m)) return false;
    uintptr_t at = m[30] & 0x3FFFFFFF;                         // as the ARM sees it
    size_t size = m[31], pitch = m[35];
    w = (int)m[3];
    h = (int)m[4];
    if (!at || w < 320 || h < 200 || m[18] != 32 || pitch < (size_t)w * 4 || size < pitch * h * pages) return false;
    memory = at;
    screen = { w, h, pages, pitch, 0 };
    return true;
}

// The firmware does not know how many pictures a second the monitor shows (a 4K monitor gets 30 from it), but it can wait until the next one
// begins. So this takes a few of them. An answer that comes late makes one time too long and the next one too short: the middle one counts
static void ask_monitor(void)
{
    enum { TIMES = 7 };
    uint64_t us[TIMES], last = 0;
    for (int i = -1; i < TIMES; i++) {                         // the first answer only says where a picture begins
        uint32_t m[] = { 0x4800e, 4, 4, 0 };
        CBcmPropertyTags firmware;
        if (!firmware.GetTags(m, sizeof m)) return;
        uint64_t at = clock_us(), took = at - last;
        last = at;
        if (i < 0) continue;
        int k = i;
        for (; k > 0 && us[k - 1] > took; k--) us[k] = us[k - 1];
        us[k] = took;
    }
    uint64_t usual = us[TIMES / 2];
    if (usual > 1000 && usual < 50000) screen.turn = (unsigned)(usual + usual / 256);        // a little longer: never two pages in one turn
}

// Circle treats this memory like the registers of a chip: each write waits for the one before. As "normal memory without a cache" the
// processor may collect them, which is many times faster. Kind 3 of memory is from our patch: each core has to know it.
static void collect_writes(void)
{
    uint64_t table;
    asm volatile("mrs %0, ttbr0_el1" : "=r"(table));
    auto level2 = (TARMV8MMU_LEVEL2_DESCRIPTOR *)table;
    for (uint64_t page = memory >> 16; page <= (memory + screen.pitch * screen.h * screen.pages - 1) >> 16; page++) {
        auto entry = (TARMV8MMU_LEVEL3_DESCRIPTOR *)((uint64_t)level2[page / 8192].Table.TableAddress << 16) + page % 8192;
        TARMV8MMU_LEVEL3_DESCRIPTOR changed = *entry;
        if (changed.Page.AttrIndx != ATTRINDX_DEVICE) continue;
        changed.Page.AttrIndx = 3;
        *(volatile uint64_t *)entry = 0;                       // a page may not change while the processor remembers how it was
        asm volatile("dsb ish; tlbi vaae1is, %0; dsb ish; isb" : : "r"(page << 4));
        memcpy(entry, &changed, sizeof changed);
        asm volatile("dsb ish; isb");
    }
}

bool screen_open(int w, int h)
{
    if (!ask(w, h, 3) && !ask(1280, 720, 3) && !ask(w, h, 1)) return false;
    if (screen.w != w || screen.h != h) say("screen: %dx%d is not possible", w, h);
    collect_writes();
    ask_monitor();
    char hz[40] = "";
    if (screen.turn) text(hz, sizeof hz, ", monitor with %u Hz", (1000000 + screen.turn / 2) / screen.turn);
    say("screen: %dx%d, %d pages%s", screen.w, screen.h, screen.pages, hz);
    return true;
}

uint32_t *screen_page(int page) { return (uint32_t *)(memory + screen.pitch * screen.h * page); }

void screen_flip(int page)
{
    asm volatile("dsb sy");                                    // all of it has arrived there
    if (screen.pages < 2) return;
    uint32_t m[] = { 0x48009, 8, 8, 0, (uint32_t)(page * screen.h) };
    CBcmPropertyTags firmware;
    firmware.GetTags(m, sizeof m);
}
