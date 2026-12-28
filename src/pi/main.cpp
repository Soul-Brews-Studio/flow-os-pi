// The start on the bare Pi: the parts of Circle that everything else needs, the card with the settings, and then the picture first,
// everything else after it.
#include "pi.h"
#if RASPPI >= 4
#include <circle/bcm2711int.h>
#else
#include <circle/bcm2836.h>
#include <circle/memio.h>
#endif
#include <circle/bcmpropertytags.h>
#include <circle/cputhrottle.h>
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/sched/scheduler.h>
#include <circle/serial.h>
#include <circle/startup.h>
#include <circle/synchronize.h>
#include <circle/timer.h>

struct settings settings;

uint64_t clock_us(void)                                        // in two parts: all of it times a million is too large a number after some days
{
    uint64_t count, rate;
    asm volatile("isb; mrs %0, cntpct_el0; mrs %1, cntfrq_el0" : "=r"(count), "=r"(rate));
    return count / rate * 1000000 + count % rate * 1000000 / rate;
}
static uint64_t begin;                                         // the clock goes on when the system starts again
uint32_t now(void) { return (uint32_t)((clock_us() - begin) / 1000); }
uint32_t ago(uint32_t when) { uint32_t ms = now() - when; return ms > UINT32_MAX - 1000 ? 0 : ms; }

void let_others(unsigned ms)
{
    if (ms) CScheduler::Get()->MsSleep(ms);
    else CScheduler::Get()->Yield();
}

void restart(void)
{
    remote_end();
    let_others(200);                                           // the log gets out
    reboot();
    for (;;) { }
}

// ---- sleeping. Each core has a timer of its own, which Circle leaves alone: the virtual one

static void alarm_off(void *) { asm volatile("msr cntv_ctl_el0, xzr; isb"); }

void sleep_start(void)                                         // its interrupt gets as far as this core
{
    unsigned core = CMultiCoreSupport::ThisCore();
#if RASPPI >= 4
    if (core == 0) CInterruptSystem::Get()->ConnectIRQ(GIC_PPI(11), alarm_off, NULL);  // the handler is the same for all cores
    else CInterruptSystem::EnableIRQ(GIC_PPI(11));
#else
    uintptr_t control = ARM_LOCAL_TIMER_INT_CONTROL0 + 4 * core;
    write32(control, read32(control) | 1 << 3);
#endif
}

void sleep_until(uint64_t us)
{
    uint64_t count, rate, at = clock_us();
    if (at >= us) return;
    asm volatile("isb; mrs %0, cntvct_el0; mrs %1, cntfrq_el0" : "=r"(count), "=r"(rate));
    asm volatile("msr DAIFSet, #2");                           // an interrupt still wakes the core, but only its handler comes later
    asm volatile("msr cntv_cval_el0, %0; msr cntv_ctl_el0, %1; isb; dsb sy; wfi" : : "r"(count + (us - at) * rate / 1000000), "r"(1ul));
    alarm_off(NULL);
    asm volatile("msr DAIFClr, #2; isb");
}

static volatile int waking;
awake::awake(void) { waking = waking + 1; }
awake::~awake(void) { waking = waking - 1; }

// The last in the round of the tasks. If all of them wait, the next thing to happen is an interrupt. Some wait for a time, or for another
// core: they get their turn at least each millisecond.
class Rest : public CTask
{
public:
    Rest(void) : CTask(0x2000) { SetName("rest"); }
    void Run(void) override
    {
        for (;; let_others())
            if (!waking) sleep_until(clock_us() + 1000);
    }
};

// ---- the temperature. From 80 degrees on the firmware slows the processor down by itself, in small steps

static int degrees, mhz;
static volatile unsigned weak, hot;                            // how often it was held back
int temperature(void) { return degrees; }
int clock_mhz(void) { return mhz; }

// One question to the firmware at a time, whoever asks: core 1 turns the pages while core 0 starts USB and the network, or wants to know how warm it is. The
// linker leads all calls from other files to here (--wrap in the Makefile), those inside of Circle, too. Some answers take until the monitor begins a turn
static CSpinLock one_question(TASK_LEVEL);
extern "C" {
boolean __real__ZN16CBcmPropertyTags7GetTagsEPvj(CBcmPropertyTags *, void *, unsigned);
boolean __wrap__ZN16CBcmPropertyTags7GetTagsEPvj(CBcmPropertyTags *firmware, void *tags, unsigned size)
{
    alone me(one_question);
    return __real__ZN16CBcmPropertyTags7GetTagsEPvj(firmware, tags, size);
}
boolean __real__ZN16CBcmPropertyTags6GetTagEjPvjj(CBcmPropertyTags *, u32, void *, unsigned, unsigned);
boolean __wrap__ZN16CBcmPropertyTags6GetTagEjPvjj(CBcmPropertyTags *firmware, u32 what, void *tag, unsigned size, unsigned asked)
{
    alone me(one_question);
    return __real__ZN16CBcmPropertyTags6GetTagEjPvjj(firmware, what, tag, size, asked);
}
}

// The firmware also slows it down when the power supply is too weak. Nothing else tells that to anybody
static void ask_speed(void)
{
    static uint32_t told;
    uint32_t m[] = {
        0x30047, 8, 4, 3, 0,                                   // 0: the clock of the processor (3), measured
        0x30046, 4, 4, 0xffff,                                 // 5: what has held it back since the last question
    };
    CBcmPropertyTags firmware;
    if (!firmware.GetTags(m, sizeof m)) return;
    if (m[2] & 0x80000000) mhz = (int)((m[4] + 500000) / 1000000);
    uint32_t why = m[7] & 0x80000000 ? (m[8] | m[8] >> 16) & 15 : 0;                    // 1: the voltage. 2, 4 or 8 without it: heat
    why = why & 1 ? 1 : why ? 2 : 0;
    if (why & ~told & 1) say("power: too little voltage. The processor gets slower, and the picture coarser. It needs a power supply with %s", BOARD_POWER);
    if (why & ~told & 2) say("processor: %d degrees are too hot, it runs with %d MHz now. It needs a heat sink or a small fan", degrees, mhz);
    told |= why;                                               // once is enough
    if (why & 1) weak = weak + 1;
    if (why & 2) hot = hot + 1;
}

struct processor processor(bool ask)
{
    if (ask) degrees = (int)CCPUThrottle::Get()->GetTemperature(), ask_speed();
    return { mhz, degrees, weak, hot };
}

class Watch : public CTask
{
public:
    Watch(CCPUThrottle *t) : throttle(t) { SetName("watch"); }
    void Run(void) override
    {
        for (;; let_others(4000)) {
            degrees = (int)throttle->GetTemperature();
            ask_speed();
        }
    }

private:
    CCPUThrottle *throttle;
};

int main(void)
{
    begin = clock_us();
    CKernelOptions options;
    CDeviceNameService names;
    CInterruptSystem interrupts;                               // the one that Circle has started already
    static CSerialDevice serial(&interrupts);
    CExceptionHandler exceptions;
    CTimer timer(&interrupts);
    CLogger logger(LogNotice);                                 // without a timer: the log has its own times
    CScheduler scheduler;
    CCPUThrottle speed(CPUSpeedMaximum);
    log_start();
    if (!serial.Initialize(115200) || !timer.Initialize()) return EXIT_HALT;
    sleep_start();
    shell_start(&serial);
    say(SYSTEM " on a %s, %u MB, version " VERSION, CMachineInfo::Get()->GetMachineName(), (unsigned)(CMemorySystem::Get()->GetMemSize() >> 20));

    update_start();
    size_t n = 0;
    char *file = card_start() ? card_read("flow.txt", &n) : NULL;
    settings_read(&settings, file, n);
    delete[] file;
    if (*settings.error) say("%s", settings.error);
    mic_gain(settings.gain);
    options.SetKeyMap(settings.keyboard);
#if RASPPI <= 3
    options.SetUSBFullSpeed();                                 // no hub has to translate then, which a microphone would not survive here
#endif

    loops_start();
    let_others(100);                                           // the serial port says all of this. If the Pi hangs where it asks the monitor, these are the last lines
    if (screen_open(settings.width, settings.height)) {
        shell_start(NULL);
        cores_start();
    } else {
        say("screen: the firmware gives no memory for a picture");
    }
    usb_start();
    mic_start();
    net_start();
    wifi_start();
    speech_start();
    new Watch(&speed);
    new Rest;
    for (;;) scheduler.Sleep(1000);
}
