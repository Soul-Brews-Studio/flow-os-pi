// What the files in this directory know of each other: the half of the system that runs on the bare Pi, on top of Circle. The other
// half, which knows nothing of the hardware, is in ../core.
//
// Core 0 takes all interrupts and runs the tasks: USB, both networks, the card, the shells, the web page. A task goes on until it
// waits for something. Cores 1 to 3 make the picture, and core 3 writes down what was said: whatever a task does, the orb moves on.
#pragma once
#include "../core/core.h"
#include "../core/flow.h"
#include "../core/letters.h"
#include "../core/said.h"
#include "../core/sound.h"
#include <circle/spinlock.h>

#define SYSTEM "flow-os-pi"

// ---- the board. RASPPI is 4 for a Raspberry Pi 4 Model B, 3 for a Raspberry Pi 3 Model A+: half the memory of the smallest Pi 4, one USB
// socket at another controller, and no Ethernet

enum { HAS_ETHERNET = RASPPI >= 4 };
#define BOARD_CPU (RASPPI >= 4 ? "CORTEX-A72" : "CORTEX-A53")
#define BOARD_POWER (RASPPI >= 4 ? "5.1 V and 3 A" : "5.1 V and 2.5 A")

// ---- main.cpp

extern struct settings settings;
uint32_t now(void);                                            // in ms, since the start
uint32_t ago(uint32_t when);                                   // how many ms. 0 if an interrupt or another core writes it at this moment
inline uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }
void let_others(unsigned ms = 0);                              // work, for at least so long. For tasks
[[noreturn]] void restart(void);
int temperature(void);                                         // of the processor, in degrees; 0: nobody knows
int clock_mhz(void);                                           // its real speed now, whatever it should be; 0: nobody knows

// While one of these lives, core 0 does not sleep when no task has anything to do: somebody asks the hardware again and again.
struct awake { awake(void); ~awake(void); };

void sleep_start(void);                                        // before a core sleeps for the first time
void sleep_until(uint64_t us);                                 // this core, until that time (clock_us) or any interrupt
uint64_t clock_us(void);

// Interrupts and several cores: whoever holds it has the thing for itself, for a few microseconds
struct alone {
    alone(CSpinLock &l) : lock(l) { lock.Acquire(); }
    ~alone(void) { lock.Release(); }
    CSpinLock &lock;
};

// ---- log.cpp

enum { LOG_LINES = 256, LOG_LENGTH = 200 };
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));      // a line for the log. From anywhere
unsigned log_count(void);                                      // of lines since the start
bool log_line(unsigned n, char to[LOG_LENGTH]);                // the n-th; false: that is too long ago, or not yet
void log_start(void);                                          // what Circle has to say goes here, too

// ---- card.cpp: the SD card

bool card_start(void);                                         // false: there is none that works
enum { CARD_READ = 65535 };                                    // small on purpose: Circle never uses the memory of blocks over 512 KB again
char *card_read(const char *name, size_t *n);                  // a file, or this much of its beginning, for delete[]; NULL: it is not there
size_t card_file(const char *name);                            // how long a file is. 0: it is not there
bool card_load(const char *name, char *to, size_t n);          // all of it, however large. "to" has 64 KB more room than its n bytes
bool card_write(const char *name, const void *from, size_t n);  // all of it or, if something goes wrong, what was there before
bool card_works(void);
void card_size(unsigned *mb, unsigned *free_mb);
bool card_ok(int result);                                      // of FatFs. false: the card did not answer

// ---- screen.cpp

struct screen { int w, h, pages; size_t pitch; unsigned turn; };               // turn: us that the monitor shows one picture; 0: nobody knows
extern struct screen screen;
bool screen_open(int w, int h);
uint32_t *screen_page(int page);                               // slow memory, only for writing
void screen_flip(int page);                                    // shows this one

// ---- cores.cpp: the picture

struct look { bool voice, outward, words, console, power; };   // what the keys change
extern volatile struct look look;
extern struct pointer pointer;                                 // written by usb.cpp
extern volatile uint32_t pointer_seen;                         // when it moved, in ms
struct drawn { float fps, ms; int cell; unsigned frames; struct sound_frame sound; };
struct drawn picture(void);                                    // how it goes
void picture_status(const char *line);                         // the second line of text
void cores_start(void);
void cores_call(void);                                         // speech_thinks() is true from now on
void cores_panic(void);                                        // the last lines of the log instead of the picture; then nothing more
extern struct console console;                                 // the shell on the screen
extern struct editor typed;
extern CSpinLock console_lock;                                 // for both

// ---- mic.cpp

struct mic { bool there, silent, hat; char name[64]; unsigned rate, channels; uint64_t frames; };
struct mic mic(void);                                          // the one that counts: from USB, else the two of the HAT
struct hat { bool there, button; char name[100]; };            // name: or why there is none
struct hat hat(void);
void mic_start(void);                                          // looks for the HAT. The USB task looks for the others
void mic_look(bool changed);                                   // is one there? is it gone? For the USB task. changed: something was plugged in or out
void mic_newest(float *to, int n);                             // the last n samples of both channels, times gain. For any core
uint64_t mic_frames(void);                                     // that came since the start
bool mic_copy(uint64_t from, int16_t (*to)[2], unsigned n);    // false: they are not there yet, or not any more
void mic_gain(int db);
int mic_gain(void);

// ---- hat.cpp: the ReSpeaker 2-Mics Pi HAT: two microphones, a button, three lights

bool hat_find(char *name, size_t size);                        // asks the bus. false: there is none, and name says why. For a task: up to
                                                               // 1 s, and 4.5 s if the chip has another crystal
typedef void hat_put(const int16_t (*from)[2], unsigned n);    // frames; from an interrupt
bool hat_listen(hat_put *put);                                 // 48000 Hz, both channels, after 1.4 s. false: it does not start. For a task
void hat_stop(void);                                           // put comes no more after it. For a task
bool hat_button(void);                                         // pressed, without bouncing. Look at it at least 20 times a second
void hat_lights(const uint32_t colour[3]);                     // 0x00RRGGBB, linear; from a task, 60 times a second if need be

// ---- usb.cpp: the ports, keyboards and pointers

void usb_start(void);
int usb_list(char (*to)[100], int max);                        // what is plugged in, one line for each
void flip_look(void);                                          // the key V, the middle button, and the button of the HAT

// ---- net.cpp: the cable. wifi.cpp: the air

struct link { bool there, up; char address[16], mac[18]; };
class CNetSubSystem;
void net_start(void);
struct link net_link(CNetSubSystem *net);
struct link net_cable(void);
CNetSubSystem *cable_net(void);                                // NULL: it has no address
void wifi_start(void);
struct air { struct link link; bool wanted; const char *state; int mhz, dbm, refused; };
struct air wifi_air(void);
CNetSubSystem *wifi_net(void);

// ---- listen.cpp: speech to text

struct writing { enum said_state state; int part, ms; char text[1600]; };              // ms: from the end of the phrase until it was there
struct spoken { unsigned number; uint32_t ended; float seconds; struct writing by[SAID_ROWS]; };
struct speech {                                                // how it goes, in numbers
    bool on;
    unsigned phrases;
    int writers;
    struct { char name[16]; bool busy; unsigned written, failed, lost; int ms; } by[SAID_ROWS];
};
void speech_start(void);
struct speech speech(void);
const struct spoken *speech_spoken(unsigned number);           // what was said: only for the shell. NULL: that was too long ago
void speech_turn(bool on);
// A WAV file instead of the microphone. For a shell: show gets the number of each phrase as soon as it is written down, and gone says that
// nobody waits for them any more. NULL: all went well
const char *speech_hear(const char *path, void (*show)(class Shell *, unsigned number), bool (*gone)(class Shell *), class Shell *);
bool speech_thinks(void);                                      // the model on the card has work, for any core
enum { SPEECH_PIECE = 2500 };                                  // us: no piece of it takes longer on a real Pi. In the emulator 50 ms
bool speech_piece(void);                                       // does one. false: just now the others have all of them
const struct said *speech_page(int *strength);                 // for core 1, between two pictures. NULL: there is nothing to show

// ---- web.cpp, state.cpp, shell.cpp (and shell.h)

void web_start(CNetSubSystem *net);
void net_opens(CNetSubSystem *net);                            // the page and ssh, as soon as this network has given us an address
int state(char *to, size_t size);                              // one line of JSON: the shell and the web page show it
class CSerialDevice;
void shell_start(CSerialDevice *port);                         // NULL: on the screen, with a USB keyboard
void shell_key(const char *keys);                              // from a keyboard, for the shell on the screen. From an interrupt, too

// ---- remote.cpp: the shell for other computers, with ssh

void remote_start(CNetSubSystem *net);                         // only if flow.txt names a key that may come in
int remote_inside(char *who, size_t size);                     // how many are logged in, and the names of their keys
void remote_end(void);                                         // the Pi starts again: says goodbye to everybody
