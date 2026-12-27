// The picture. Core 1 leads: it listens, decides how everything looks, hands out the work and shows the page. Cores 2 and 3 help, but as
// long as there is a phrase to write down, core 3 does that.
#include "pi.h"
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/synchronize.h>
#include <math.h>
#include <string.h>

volatile struct look look;
struct pointer pointer;
volatile uint32_t pointer_seen;
struct console console;
struct editor typed;
CSpinLock console_lock(IRQ_LEVEL);

static struct flow *flow;
static volatile bool stop;                                     // for good: something is broken

// ---- work for several cores

// The next piece (bits 0-15), how many there are (16-31), of which step (32-39), and a number that comes again after a day at the earliest (40-63).
// It changes only as a whole: a core that comes late finds that the work is done, and never does a piece of the wrong step.
static uint64_t ticket;
static int done;

static bool help(void)                                         // does one piece; false: there is none
{
    uint64_t t = __atomic_load_n(&ticket, __ATOMIC_ACQUIRE);
    if ((t & 0xffff) >= (t >> 16 & 0xffff)) return false;
    if (__atomic_compare_exchange_n(&ticket, &t, t + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        flow_piece(flow, (int)(t >> 32 & 0xff), (int)(t & 0xffff));
        __atomic_add_fetch(&done, 1, __ATOMIC_RELEASE);
    }
    return true;
}

static void together(int step)
{
    static uint64_t number;
    int pieces = flow_pieces(flow, step);
    __atomic_store_n(&done, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&ticket, ++number << 40 | (uint64_t)step << 32 | (uint64_t)pieces << 16, __ATOMIC_RELEASE);
    asm volatile("dsb ish");
    for (unsigned core = 2; core < CORES && pieces > 1; core++) CMultiCoreSupport::SendIPI(core, IPI_USER);
    while (!stop && help()) { }
    while (__atomic_load_n(&done, __ATOMIC_ACQUIRE) < pieces) asm volatile("yield");   // after a stop: for ever
}

// ---- speech to text

// Core 3 writes down a phrase and does nothing else until the text is there. Cores 1 and 2 draw, and help while they wait for the next
// picture. So neither the picture nor the text has to wait for the other one, however long they take
enum { WRITER = 3 };
static uint64_t rest;                                          // until then no picture needs cores 1 and 2 (clock_us)

void cores_call(void)                                          // a phrase has come. The next picture, which calls them as well, may be late
{
    asm volatile("dsb ish");
    for (unsigned core = 1; core < CORES && screen.w; core++) CMultiCoreSupport::SendIPI(core, IPI_USER);
}

static void wait_for_work(bool writer)                         // until somebody calls. If that is just now it is not lost: "wfi" sees it
{
    asm volatile("msr DAIFSet, #2");
    uint64_t t = __atomic_load_n(&ticket, __ATOMIC_ACQUIRE);
    if ((t & 0xffff) >= (t >> 16 & 0xffff) && !(writer && speech_thinks())) asm volatile("dsb sy; wfi");
    asm volatile("msr DAIFClr, #2; isb");
}

static bool think(bool always)                                 // false: there is nothing to do, or no time
{
    if (stop || !speech_thinks()) return false;
    if (!always && clock_us() + SPEECH_PIECE > __atomic_load_n(&rest, __ATOMIC_ACQUIRE)) return false;
    if (!speech_piece()) asm volatile("yield");                // the others have the last pieces of a step, and another one comes soon
    return true;
}

[[noreturn]] static void never_again(void)
{
    for (;;) asm volatile("wfi");
}

// ---- text over the picture

static struct front {                                          // stays as it is while a picture gets drawn
    bool words, console, pointer;
    char top[CONSOLE_COLUMNS], middle[CONSOLE_COLUMNS], bottom[CONSOLE_COLUMNS], prompt[220], error[sizeof settings.error];
    int lines;                                                 // of the one in the middle
    int x, y;
    struct page page;
    const struct said *said;                                   // what was said
    int strength;
} front;

enum { ICE = 0x9ee6ff, MINT = 0x6bffcc, GOLD = 0xffd257, WARM = 0xf4ecd8, FADED = 0x8fa9c8 };              // the first two: flowengine

static CSpinLock status_lock(IRQ_LEVEL);
static char status[CONSOLE_COLUMNS];                           // of networks and microphone, from core 0
static struct drawn drawn;

void picture_status(const char *line)
{
    alone me(status_lock);
    text(status, sizeof status, "%s", line);
}

struct drawn picture(void)
{
    alone me(status_lock);
    return drawn;
}

static void dot(uint32_t *rows, size_t pitch, int width, int y0, int y1, int x, int y)                  // the pointer, soft at its edge
{
    for (int dy = -8; dy <= 8; dy++) {
        if (y + dy < y0 || y + dy >= y1) continue;
        uint32_t *row = (uint32_t *)((char *)rows + (size_t)(y + dy - y0) * pitch);
        for (int dx = -8; dx <= 8; dx++) {
            int far = dx * dx + dy * dy, part = far < 20 ? 256 : 256 - (far - 20) * 256 / 45;
            if (part <= 0 || x + dx < 0 || x + dx >= width) continue;
            uint32_t p = row[x + dx], rest = 256 - part;
            row[x + dx] = (((p & 0xff00ff) * rest + (GOLD & 0xff00ffu) * part) >> 8 & 0xff00ff)
                        | (((p & 0x00ff00) * rest + (GOLD & 0x00ff00u) * part) >> 8 & 0x00ff00);
        }
    }
}

static void over(void *, uint32_t *rows, size_t pitch, int width, int y0, int y1)                       // on any core
{
    const struct letters *small = &letters_small;
    if (front.console) {
        letters_shade(rows, pitch, width, y0, y1, 0, 0, width, screen.h, 64);
        int y = screen.h - 24 - small->h;
        letters_draw(rows, pitch, width, y0, y1, small, 22, y, front.prompt, GOLD, 255);
        for (int i = front.page.rows - 1; i >= 0; i--) {
            y -= small->h;
            letters_draw(rows, pitch, width, y0, y1, small, 22, y, front.page.line[i], front.page.kind[i] ? WARM : FADED, 255);
        }
    } else {
        if (front.said) said_draw(front.said, rows, pitch, width, y0, y1, front.strength);
        if (front.words) {
            letters_draw(rows, pitch, width, y0, y1, small, 22, 20, front.top, ICE, 255);
            letters_draw(rows, pitch, width, y0, y1, small, 22, 20 + small->h, front.middle, ICE, 150);
            letters_draw(rows, pitch, width, y0, y1, small, 22, 20 + (1 + front.lines) * small->h, front.error, GOLD, 255);              // not everybody has a serial cable
            letters_draw(rows, pitch, width, y0, y1, small, 22, screen.h - 20 - small->h, front.bottom, MINT, 255);
        }
    }
    if (front.pointer) dot(rows, pitch, width, y0, y1, front.x, front.y);
}

static void prepare(const struct sound_frame *s, const struct mic *m)      // before the drawing begins, on core 1
{
    front.words = look.words;
    front.console = look.console;
    front.said = speech_page(&front.strength);
    front.pointer = pointer_seen && ago(pointer_seen) < 3000;
    front.x = pointer.x;
    front.y = pointer.y;
    if (front.console) {
        alone me(console_lock);
        console_page(&console, &front.page, (screen.h - 44) / letters_small.h - 1);
        text(front.prompt, sizeof front.prompt, "flow> %s%s", typed.n ? typed.line : "", now() / 500 % 2 ? "_" : " ");
    } else if (front.words) {
        const bool wide = screen.w >= 800;                     // there is room for all of it
        const char *signal = !m->there ? "NO MICROPHONE, PLUG ONE IN" : m->silent ? "NOTHING COMES FROM IT" : s->speaking ? "SPEAKING" : "LISTENING";
        text(front.top, sizeof front.top, "FLOWENGINE // BARE-METAL   %dX%d   FPS %3.0f", screen.w, screen.h, drawn.fps);
        if (wide) text(front.top + strlen(front.top), sizeof front.top - strlen(front.top), "   CPU: 3 X %s, NO GPU", BOARD_CPU);
        if (!wide) text(front.bottom, sizeof front.bottom, "LVL %.2f   VOICE %3.0f%%   SIGNAL: %s", s->level, s->voice * 100, signal);
        else text(front.bottom, sizeof front.bottom, "LVL %.2f   PEAK %.2f   PEAK-HZ %5.0f   VOICE %3.0f%%   BASS %.2f   SIGNAL: %s", s->level, s->peak, s->peak_hz, s->voice * 100, s->bass, signal);
        const int most = (screen.w - 2 * 22) / letters_small.w;
        text(front.error, sizeof front.error, "%s", settings.error);
        text_fold(front.error, most, " ");
        alone me(status_lock);
        memcpy(front.middle, status, sizeof front.middle);
        front.lines = text_fold(front.middle, most, "   ");
    }
}

// ---- how many of the soft parts get calculated

// A picture has to be ready in time. A finer one costs little more, so it is taken as soon as it would fit. If it does not, the next try
// is half a minute later, then a whole one, and so on. Nobody sees such a change: more than that moves in 1/60 s. Finer than 4 looks no
// better, and coarser than 8 would be no faster.
static int choose(int cell, float ms, float budget)
{
    static int wait, pause = 15;                               // seconds
    if (wait) wait--;
    if (ms > budget && cell < 8) {
        if (pause < 1800) pause *= 2;
        wait = pause;
        return cell * 2;
    }
    return cell > 4 && !wait && ms * 1.25f < budget ? cell / 2 : cell;
}

// ---- the leader

static float toward(float from, float to, float up, float down)                    // at most so far
{
    return to > from + up ? from + up : to < from - down ? from - down : to;
}

[[noreturn]] static void lead(void)
{
    static struct sound sound;
    static struct sound_frame heard, shown;
    static float window[SOUND_WINDOW];
    unsigned rate = 48000;
    sound_start(&sound, (float)rate);

    const uint64_t wanted = 1000000 / settings.fps, period = wanted > screen.turn ? wanted : screen.turn;
    float power = 0, budget = (float)period / 1000, sum = 0;
    int page = 0, cell = 8, pictures = 0, timed = 0;
    uint64_t next = clock_us(), last = next, second = next, flipped = 0;
    double seconds = 0;
    flow_quality(flow, cell);
    flow_over(flow, over, NULL);

    for (;;) {
        __atomic_store_n(&rest, next, __ATOMIC_RELEASE);
        if (speech_thinks()) {
            asm volatile("dsb ish");
            CMultiCoreSupport::SendIPI(2, IPI_USER);
        }
        while (clock_us() < next && !stop)
            if (!think(false)) sleep_until(next);
        uint64_t start = clock_us();
        next = next + period > start ? next + period : start;
        float dt = (float)(start - last) / 1000000;
        if (dt > 0.1f) dt = 0.1f;
        last = start;

        struct mic m = mic();
        if (m.there && m.rate != rate) sound_start(&sound, (float)(rate = m.rate));
        mic_newest(window, SOUND_WINDOW);
        sound_hear(&sound, window, dt, &heard);

        sound_ease(&sound, &heard, dt, &shown);
        const struct sound_frame *s = look.voice ? &shown : &heard;                    // the app eases what its picture gets, flowengine does not
        power = toward(power, look.power, dt / 0.35f, dt / 0.25f);
        struct flow_look l = { };
        sound_rest(&sound, power > 0, dt, &l.rest, &l.breath);
        seconds += look.voice ? dt * (1 - l.rest) : dt;                                // the voice box stands still while nobody speaks
        l.time = (float)fmod(seconds, FLOW_AGAIN);
        l.level = s->level;
        l.peak = s->peak;
        l.bass = s->bass;
        l.voice = s->voice;
        l.flip = look.outward;
        l.box = look.voice;
        l.power = power;
        l.spectrum = s->spectrum;

        prepare(&heard, &m);
        flow_frame(flow, &l, screen_page(page), screen.pitch);
        for (int step = 0; step < FLOW_STEPS; step++) {
            if (stop) never_again();
            together(step);
        }
        uint64_t end = clock_us();
        // Not two in one turn of the monitor: the oldest page would still be on it, and that is the one that gets drawn next
        while (clock_us() < flipped + period && !stop) sleep_until(flipped + period);
        if (stop) never_again();
        screen_flip(page);
        flipped = clock_us();
        page = (page + 1) % screen.pages;

        if (!speech_thinks()) sum += (float)(end - start) / 1000, timed++;             // without core 3 it takes longer, but not for long
        pictures++;
        alone me(status_lock);
        drawn.sound = heard;
        drawn.frames++;
        if (end - second < 1000000) continue;
        drawn.fps = (float)pictures * 1000000 / (float)(end - second);
        if (timed) {
            drawn.ms = sum / (float)timed;
            cell = choose(cell, drawn.ms, budget * 0.95f);
            if (cell != drawn.cell) flow_quality(flow, drawn.cell = cell);
        }
        pictures = timed = 0, sum = 0, second = end;
    }
}

// ---- the cores

class Cores : public CMultiCoreSupport
{
public:
    Cores(void) : CMultiCoreSupport(CMemorySystem::Get()) { }
    void Run(unsigned core) override
    {
        asm volatile("msr fpcr, %0" : : "r"(3ul << 24));      // numbers too small to matter are 0: calculating with them takes long
        if (core == 1) {
            sleep_start();
            size_t size = flow_size(screen.w, screen.h);
            char *memory = new char[size + 64];
            flow = flow_start(memory + (64 - (uintptr_t)memory % 64), screen.w, screen.h);
            lead();
        }
        while (!stop)
            if (!(core == WRITER && think(true)) && !help() && !think(false)) wait_for_work(core == WRITER);
        never_again();
    }
    void IPIHandler(unsigned core, unsigned ipi) override
    {
        if (ipi != IPI_USER) CMultiCoreSupport::IPIHandler(core, ipi);
    }
};

void cores_start(void)
{
    look.voice = settings.voice;
    look.outward = settings.outward;
    look.words = settings.words;
    pointer.w = screen.w, pointer.h = screen.h;
    pointer.x = screen.w / 2, pointer.y = screen.h / 2;
    static Cores cores;
    if (!cores.Initialize()) say("screen: the other processor cores do not start");
}

// The last lines of the log, in all pages. Whatever is broken, this must not need it: no other core, no task, no question to the firmware
void cores_panic(void)
{
    if (!screen.w) return;
    stop = true;
    asm volatile("dsb ish; sev");
    for (uint64_t start = clock_us(); clock_us() - start < 300000;) { }                // a piece takes at most a few milliseconds
    static uint32_t rows[16 * 1920];
    enum { AT_ONCE = 16 };
    int lines = (screen.h - 80) / letters_small.h;
    if (lines > 40) lines = 40;
    unsigned end = log_count(), first = end > (unsigned)lines ? end - lines : 0;
    for (int y0 = 0; y0 < screen.h && screen.w <= 1920; y0 += AT_ONCE) {
        int y1 = y0 + AT_ONCE > screen.h ? screen.h : y0 + AT_ONCE;
        for (int i = 0; i < AT_ONCE * screen.w; i++) rows[i] = 0x1a1030;
        letters_draw(rows, screen.w * 4, screen.w, y0, y1, &letters_small, 22, 20, SYSTEM " has stopped. The last lines of its log:", GOLD, 255);
        char line[LOG_LENGTH];
        for (unsigned n = first; n < end; n++)
            if (log_line(n, line)) letters_draw(rows, screen.w * 4, screen.w, y0, y1, &letters_small, 22, 60 + (int)(n - first) * letters_small.h, line, WARM, 255);
        for (int page = 0; page < screen.pages; page++)
            for (int y = y0; y < y1; y++)
                memcpy((char *)screen_page(page) + screen.pitch * y, rows + (y - y0) * screen.w, screen.w * 4);
    }
    asm volatile("dsb sy");
}
