// The picture, its clock, the counters and "bench": src/pi/cores.cpp, screen.cpp, times.cpp and bench.cpp as they are, with a monitor, a firmware and a
// clock that are played. Two cores take turns: core 1 leads the picture, and core 0 does what the shells do. Time only goes on where somebody works or
// waits, so a minute takes no minute, and it comes out the same each time. run.sh builds this
#include "../../src/pi/shell.h"
#include "../../src/core/ears.h"
#include "../../src/core/loops.h"
#include <circle/multicore.h>
#include <circle/bcmpropertytags.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void *operator new(size_t n) { return calloc(1, n); }
void *operator new[](size_t n) { return calloc(1, n); }
void operator delete(void *p) { free(p); }
void operator delete(void *p, size_t) { free(p); }
void operator delete[](void *p) { free(p); }
void operator delete[](void *p, size_t) { free(p); }

static int failed;
static void check(bool right, const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    printf("%s ", right ? "ok" : "FAILED"), vprintf(fmt, a), puts("");
    va_end(a);
    failed |= !right;
}

// ---- the time, and two cores that take turns

static double us = 1e6, wakes;                                 // wakes: until then core 1 has the turn
static unsigned core;                                          // the one that runs now
static bool leads;                                             // core 1 is there
static void *stack[2];                                         // of the one that does not run
static uint64_t cycles[2];                                     // each core has a counter of its own

extern "C" void other(void **mine, void *its);                 // goes on where that one was
asm(".text\n.global other\nother:\n sub sp, sp, #160\n stp x19, x20, [sp]\n stp x21, x22, [sp, #16]\n stp x23, x24, [sp, #32]\n stp x25, x26, [sp, #48]\n"
    " stp x27, x28, [sp, #64]\n stp x29, x30, [sp, #80]\n stp d8, d9, [sp, #96]\n stp d10, d11, [sp, #112]\n stp d12, d13, [sp, #128]\n stp d14, d15, [sp, #144]\n"
    " mov x9, sp\n str x9, [x0]\n mov sp, x1\n ldp x19, x20, [sp]\n ldp x21, x22, [sp, #16]\n ldp x23, x24, [sp, #32]\n ldp x25, x26, [sp, #48]\n"
    " ldp x27, x28, [sp, #64]\n ldp x29, x30, [sp, #80]\n ldp d8, d9, [sp, #96]\n ldp d10, d11, [sp, #112]\n ldp d12, d13, [sp, #128]\n ldp d14, d15, [sp, #144]\n"
    " add sp, sp, #160\n ret\n");

static uint64_t counter(void) { uint64_t n; asm volatile("isb; mrs %0, pmccntr_el0" : "=r"(n)); return n; }
static void counter(uint64_t n) { asm volatile("msr pmccntr_el0, %0; isb" : : "r"(n)); }

static void swap(void)
{
    const unsigned me = core;
    cycles[me] = counter(), counter(cycles[!me]);
    core = !me;
    other(&stack[me], stack[!me]);
}

static void count(double time)                                 // in the counters of both
{
    static double owed;
    if ((owed += time) < 100) return;                          // QEMU takes long to write one
    counter(counter() + (uint64_t)(owed * 1400)), cycles[!core] += (uint64_t)(owed * 1400);
    owed = 0;
}

static void pass(double time)                                  // the core that runs works or waits for so long
{
    if (core && us + time >= wakes) {
        const double rest = us + time - wakes, now = wakes - us;
        us = wakes, count(now);
        swap();
        return pass(rest);                                     // core 0 has waited for something else meanwhile, or not
    }
    us += time, count(time);
}

static void wait(double time)                                  // on core 0
{
    if (!leads) return pass(time);
    wakes = us + time;
    swap();
}

uint64_t clock_us(void)
{
    if (core || !leads) pass(0.3);
    else wait(10);                                             // it looks at the clock again and again, and so does the other one
    return (uint64_t)us;
}
uint32_t now(void) { return (uint32_t)(us / 1000); }
uint32_t ago(uint32_t when) { return now() - when; }
void let_others(unsigned ms) { wait(ms * 1000. + 1); }
void sleep_start(void) { }
void sleep_until(uint64_t until) { if ((double)until > us) pass((double)until - us); }

static CMultiCoreSupport *cores;
bool CMultiCoreSupport::Initialize(void) { cores = this; return true; }
unsigned CMultiCoreSupport::ThisCore(void) { return core; }

static void core_1(void) { cores->Run(1); }

static void lead_again(void)                                   // core 1 begins, as after a start
{
    enum { SIZE = 1 << 20 };
    static char room[SIZE] __attribute__((aligned(16)));
    auto top = (void **)(room + SIZE - 160);
    memset((void *)top, 0, 160);
    top[11] = (void *)core_1;                                  // x30
    stack[1] = top, leads = true;
}

// ---- the monitor and the firmware

enum { LINES = 1125, BLANK = 45 };
static double turn, call;                                      // us of the monitor; of a flip. call below 0: it comes back so many us after the page has changed
static bool has_lines;
static long held[8], last_seen;                                // so many pictures stayed for 0, 1, 2 ... real turns

static uint32_t registers[4];
uintptr_t played_io;
u32 read32(uintptr_t at)
{
    if (!has_lines || at != played_io + 0x400058) return 0;
    const double in = us / turn, y = (in - (double)(long)in) * LINES - BLANK;      // the page changes, then nothing is shown for some lines
    return y > 0 ? (u32)y : 0;
}

bool CBcmPropertyTags::GetTags(void *what, unsigned)
{
    auto m = (uint32_t *)what;
    const long next = (long)(us / turn) + 1;
    if (m[0] == 0x48003) m[18] = 32, m[30] = 1 << 20, m[31] = m[8] * m[9] * 4, m[35] = m[8] * 4;
    if (m[0] == 0x4800e) pass((double)next * turn + 20 - us);
    if (m[0] == 0x48009) {
        const long stayed = next - last_seen;
        held[stayed < 7 ? stayed : 7]++, last_seen = next;
        pass(call < 0 ? (double)next * turn - call - us : call);
    }
    return true;
}

static void plug(double hz, bool lines)
{
    turn = 1e6 / hz, has_lines = lines;
    played_io = lines ? (uintptr_t)registers - 0x400058 : 0x80000000;              // there is nothing
    leads = false;
    screen_open(1280, 720);
}

// ---- the drawing takes as long as somebody says here

static double work;                                            // us for a picture with the coarsest soft parts, on one core
static double more[4];                                         // us that a part takes longer on purpose: what is before the steps, and the steps
static int fine = 8;
struct flow { int none; };
size_t flow_size(int, int) { return sizeof(struct flow); }
struct flow *flow_start(void *memory, int, int) { return (struct flow *)memory; }
void flow_quality(struct flow *, int cell) { fine = cell; }
void flow_over(struct flow *, void (*)(void *, uint32_t *, size_t, int, int, int), void *) { }
void flow_frame(struct flow *, const struct flow_look *, uint32_t *, size_t) { pass(work / 100 + more[0]); }
int flow_pieces(const struct flow *, int) { return 10; }
void flow_piece(struct flow *, int step, int) { pass(work * (fine == 8 ? 1 : 2.2) / 10 * (step == 2 ? .8 : .1) + more[1 + step] / 10); }

// ---- the rest of our kernel

void sound_start(struct sound *, float) { }                    // nobody hears anything, and that takes no time
void sound_hear(struct sound *, const float *, float, struct sound_frame *out) { *out = { }; }
void sound_ease(struct sound *, const struct sound_frame *heard, float, struct sound_frame *shown) { *shown = *heard; }
void sound_rest(struct sound *, int, float, float *rest, float *breath) { *rest = 1, *breath = 0; }

struct settings settings;
void say(const char *, ...) { }
unsigned log_count(void) { return 0; }
bool log_line(unsigned, char *) { return false; }
struct mic mic(void) { return { }; }
void mic_newest(float *to, int n) { memset(to, 0, sizeof *to * (size_t)n); }
const struct said *speech_page(int *) { return NULL; }
struct processor processor(bool) { return { 1400, 50, 0, 0 }; }
const struct race *loops_race(int) { return NULL; }
int loops_way(int) { return 0; }
const char *loops_name(int) { return ""; }
int ears_kind(const struct ears *) { return 1; }

// Speech to text: a phrase is so many pieces. Core 3 is not here, so core 0 does them as slowly as it can
static int left, by_leader;                                    // pieces of the phrase; what core 1 has done
static bool open;                                              // somebody has just spoken, and the phrase is not over yet
static uint32_t thoughts;
static struct spoken one;
bool speech_thinks(void) { return left; }
bool speech_piece(void)
{
    if (!left) return false;
    pmu_from(), pass(2000), pmu_to(PMU_HEAR), times_hear(2000);
    if (left) left--;
    by_leader += core;
    return true;
}
struct speech speech(void) { struct speech s = { }; s.on = true, s.seen = thoughts, s.writers = 1, strcpy(s.by[0].name, "Pi"); return s; }
const struct spoken *speech_spoken(unsigned) { return &one; }
void speech_turn(bool) { }
static void write_down(uint32_t what)
{
    for (left = 100; left; ) let_others(5), left -= left > 0;
    thoughts += what;
}
static void (*meanwhile)(void);                                // another shell does this in the second half of "bench ears"
static void open_ends(void) { if (open) open = false, write_down(77); }
bool speech_finish(bool (*)(Shell *), Shell *) { return open_ends(), true; }
const char *speech_hear(const char *, void (*show)(Shell *, unsigned), bool (*gone)(Shell *), Shell *s)
{
    static int files;
    if (meanwhile && ++files == 7) meanwhile();
    open_ends();
    for (int i = 0; i < 3; i++) {
        if (gone(s)) return "nobody waits for it any more";
        write_down(5), one = { }, strcpy(one.by[0].text, "words"), one.by[0].state = SAID_DONE, one.by[0].ms = 100, show(s, 1);
    }
    return NULL;
}

// ---- a shell

static char said[1 << 16];
static double heard_us, silent, leaves;                        // when somebody asked whether it is still there, the longest time without that, and when it goes
class Typing : public Shell
{
public:
    Typing(void) : Shell("typing") { }
    bool gone(void) override
    {
        if (us - heard_us > silent) silent = us - heard_us;
        heard_us = us;
        return leaves && us > leaves;
    }
    void type(void (*command)(Shell *, char **), const char *a = "", const char *b = "")
    {
        char none[1] = "", *words[8] = { none, (char *)a, (char *)b, none, none, none, none, none };
        *said = 0, heard_us = us, silent = 0;
        command(this, words);
    }
protected:
    void write(int, const char *, size_t) override { }
    int read(char *, int) override { return 0; }
    enum edit edit(char) override { return EDIT_NOTHING; }
};
void Shell::Run(void) { }
void Shell::print(const char *fmt, ...)
{
    va_list a;
    const size_t n = strlen(said);
    va_start(a, fmt);
    vsnprintf(said + n, sizeof said - n, fmt, a);
    va_end(a);
}
static Typing shell;

// ---- the tests

static void watch(double seconds) { memset(held, 0, sizeof held), wait(seconds * 1e6); }
static long pictures(void) { long n = 0; for (long h : held) n += h; return n; }

// For 30 s, after 30 that do not count: so many pictures a second, and nearly each stays for so many turns
static void steady(double hz, double ms, double wants, int turns, const char *what)
{
    work = ms * 1000;
    lead_again();
    wait(30e6);
    const struct drawn before = picture();
    watch(30);
    const double fps = (double)pictures() / 30;
    const long others = pictures() - held[turns];
    check(fps > wants * .99 && fps < wants * 1.01 && others <= 6, "%.2f Hz, %s, %.0f ms for a picture: %.1f a second, and all but %ld of %ld stay for %d turns (%u at another one than planned)",
          hz, what, ms, fps, others, pictures(), turns, picture().odd - before.odd);
    leads = false;
}

static void monitors(bool lines)
{
    static const struct { double hz; int turns; } all[] = { { 24, 1 }, { 50, 1 }, { 59.94, 1 }, { 60, 1 }, { 75, 2 }, { 100, 2 }, { 120, 2 }, { 144, 3 }, { 165, 3 } };
    call = 50;
    for (const auto &m : all) plug(m.hz, lines), steady(m.hz, 4, m.hz / m.turns, m.turns, lines ? "with a counter of its lines" : "without a counter");
}

static void slow_flips(bool lines)                             // nobody knows yet what the firmware of a real board does
{
    plug(60, lines);
    for (int late = 20; late <= 1000; late += 980) {
        call = -late;
        static char what[100];
        text(what, sizeof what, "%s counter, the firmware answers %d us after the page has changed", lines ? "with a" : "without a", late);
        steady(60, 5, 60, 1, what), steady(60, 11, 60, 1, what), steady(60, 20, 30, 2, what);
    }
    call = 50;
    steady(60, 20, 30, 2, "a firmware that answers at once");
}

static void sentences(void)                                    // the later ones get as much help between two pictures as the first
{
    plug(60, true);
    work = 6000;
    lead_again();
    int done[2];
    for (int &d : done) wait(5e6), by_leader = 0, left = 400, wait(4e6), d = by_leader, left = 0, wait(120e6);
    check(done[0] > 200 && done[1] > done[0] * 9 / 10, "core 1 does %d pieces of a phrase between its pictures, and %d of one two minutes later", done[0], done[1]);
    leads = false;
}

static void counters(void)
{
    double most = 0;
    plug(60, true);
    work = 10000;
    lead_again();
    for (int i = 0; i < 20; i++) {                             // some of them begin in the middle of a piece
        shell.type(pmu), wait(1e6 + i * 137), shell.type(pmu);
        const char *at = strstr(said, "picture, step 3");
        unsigned long n = 0, each = 0;
        if (at) sscanf(at + 24, "%lu%lu", &n, &each);
        if ((double)each > most) most = (double)each;
        shell.type(pmu, "off"), wait(20e6);
    }
    check(most > 1e6 && most < 4e6, "\"pmu\" 20 times, with 20 s of \"pmu off\" between them: never more than %.0f cycles for a piece of 0.8 to 1.8 ms", most);
    leads = false;
}

static void benches(void)
{
    plug(60, true);
    work = 60000;
    lead_again();
    wait(1e6);
    shell.type(bench, "ears", "x.wav");
    check(strstr(said, "this counts"), "\"bench ears\": the same checksums ten times");
    open = true, shell.type(bench, "ears", "x.wav");
    check(strstr(said, "this counts"), "and also if somebody has spoken just before it");
    shell.type(bench, "flow", "30");
    check(strstr(said, "this counts") && silent < 1e5, "\"bench flow\": the same checksums, and the connection waits at most %.0f ms for its turn", silent / 1000);
    leaves = us + 1.5e6, shell.type(bench, "flow", "3000");
    check(us < leaves + 1e6, "if somebody goes in the middle of a row it ends %.0f ms later", (us - leaves) / 1000);
    leaves = 0;
}

static void parts(void)                                        // a known delay in one part shows up in that one, and the parts add up to the whole
{
    double at[5][5] = { };
    bool right = true;
    for (int late = -1; late < 4; late++) {
        if (late >= 0) more[late] = 5000;
        shell.type(bench, "flow", "10");
        const char *row = strstr(said, "screen ");             // the first one: 1 core, soft parts of 8
        double all = 0, *p = at[late + 1], most, one, two;
        if (row) sscanf(strchr(row, ' '), "%lf%lf%lf%lf%lf%lf%lf%lf", &all, &most, &one, &two, p, p + 1, p + 2, p + 3);
        right &= all > 1 && fabs(all - p[0] - p[1] - p[2] - p[3]) < .01;
        for (int k = 0; k < 4; k++) right &= late < 0 || fabs(p[k] - at[0][k] - (k == late ? 5 : 0)) < .05;
        if (late >= 0) more[late] = 0;
    }
    check(right, "\"bench flow\": each part in turn takes 5 ms longer, and that shows up there and nowhere else. The parts add up to the whole");
}

static bool parked;
static void park(void) { for (parked = true; ; ) pass(1000); }

static void new_system(void)                                   // "try" from another shell: update.cpp, go(). From here on no task gets a turn
{
    const uint64_t since = clock_us();
    for (uint64_t next = since; !parked && next - since <= 3000000; ) {
        if (clock_us() < next) continue;
        cores_leave(park);
        next += 10000;
    }
    check(parked, "a new system while the picture stands still for \"bench ears\": core 1 %s", parked ? "leaves the old one" : "does not leave the old one, so it is lost");
    exit(failed);
}

int main(void)
{
    settings.fps = 60, settings.speech = true;
    plug(60, false);
    cores_start();
    for (int lines = 0; lines < 2; lines++) monitors(lines), slow_flips(lines);          // screen.cpp looks for the counter only once: when it has found one it stays
    sentences(), counters(), benches(), parts();
    meanwhile = new_system;                                    // the last test: core 1 does not come back
    shell.type(bench, "ears", "x.wav");
    return 1;
}
