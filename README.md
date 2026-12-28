# Flow OS for the Raspberry Pi

**A Raspberry Pi that is a voice orb, and nothing else.** You speak into a USB microphone, and the orb moves with your voice.

![The orb on the screen of the emulated Pi while somebody speaks, and under it a Thai sentence that the Pi has written down](docs/orb.jpg)

There is no Linux on it, and no other operating system. One program of 1.5 MB drives the monitor, USB, the microphone, Ethernet, Wi-Fi and the SD card
itself, and writes down in Thai what you say. One card starts two boards: a **Raspberry Pi 4 Model B** and a **Raspberry Pi 3 Model A+** (2018, 512 MB).

> **One real 3 A+ with the microphone HAT has started an earlier version and shown the orb** (28 December 2026). How fast it is there nobody has measured yet.
> Everything since then, and all of the Pi 4, has only run in an emulator (QEMU). [FIRST-BOOT.md](FIRST-BOOT.md) says what to look at, in which order, and what each sign means.

No Pi at hand? [The same system runs in your browser](https://soul-brews-studio.github.io/flow-os-wasm/)
([its code](https://github.com/Soul-Brews-Studio/flow-os-wasm)).

| | |
|---|---|
| Display | two looks: a golden porthole, and a voice box. Three processor cores draw them, without the GPU. Each picture stays for whole turns of the monitor: a steady 60, 30, 20 or 15 a second. While text is written there may be fewer, so that it gets more of the processor |
| Microphone | Samson Go Mic, or another one with 16 bits and one or two channels at 16,000 to 48,000 Hz. It can be pulled out and plugged in again, on a 3 A+ only behind a hub |
| Microphone HAT | [ReSpeaker 2-Mics Pi HAT](https://wiki.seeedstudio.com/respeaker_2_mics_pi_hat_faq/), both versions, found by itself. Its button changes the look, its lights glow with a loud voice |
| Speech to text | Thai. The Pi does it with a model on its card, without any other computer. A computer in your network can do it as well, and then both texts stand under each other |
| Ethernet | on the Pi 4: an address by DHCP, and a page that shows how the system is |
| Wi-Fi | 2.4 GHz, WPA2 or open, on a Pi 4 at the same time as the cable. We tried it with a model of the chip that is not part of this repository: **in the emulator here nothing answers where the chip would be** |
| USB | keyboard, mouse, tablet, hubs, touch screens |
| Shell | at the serial port, on the screen with F1, and from another computer with ssh |
| Update | a new version over the network, without taking the card out: [SSH.md](SSH.md#a-new-system-without-taking-the-card-out) |

## Try it without a Pi

You need Linux on a computer with an Intel or AMD processor (x86-64), and docker, git, patch, curl and Python. [just](https://just.systems) is only for the
short commands: each recipe is one line around `./build`, `./run` or `./prove`.

```sh
git clone https://github.com/Soul-Brews-Studio/flow-os-pi
cd flow-os-pi
tools/ears/get.sh ready     # the model for speech to text, 34 MB. Without it, everything else works
just build                  # everything from the sources. The first time it also compiles QEMU, which takes a while
just up                     # an emulated Pi 4 with microphone and network cable, and a link to its screen
just tone 440               # its microphone hears a tone
just say test/moon.wav      # its microphone hears a sentence, and some seconds later it stands on the screen
just sh help                # its own shell
just ssh                    # the same from another computer in its network; "exit" ends it
just rm
```

The page behind the link shows the Pi's screen and takes your keyboard and mouse. It has a button that gives the Pi **your own microphone**. With
[Tailscale](https://tailscale.com) the link is an `https://` one, and everybody in your tailnet who opens it controls the emulated Pi.

`just up --board 3a+` is a Raspberry Pi 3 A+. It has no socket for a cable, so without the Wi-Fi chip it has no network here. `just up --hat 2` puts the
HAT on the pins (1 is the older version).

## Write the card

1. `just build`, then write `.work/out/flow-os-pi.img` to an SD card, for example with Raspberry Pi Imager: as a custom image, and say no to its own
   settings. There is no finished image to download, and [LICENCES.md](LICENCES.md) says why.
2. `flow.txt` on the card has all the settings, and [explains each one](card/flow.txt): Wi-Fi, picture, keyboard, speech, ssh. A cable works without any.
3. Card, monitor (on a Pi 4 the socket next to the power socket) and microphone into the Pi, then the power. To switch it off, pull the plug: that does no
   harm. It draws all the time, so give it a heat sink or a small fan.

**Keys:** V changes the look, the space bar turns the bars around, H hides the text, + and - change how loud the microphone counts, Ctrl gives power as long
as it is held, F1 opens the shell. With a mouse: middle button, right button, wheel, left button.

## Speech to text

What was said stands on the screen for 20 seconds, with the name of who has written it down and how long after your last word it was there. If two have
done it, the letters in which they differ are golden. The Pi begins to write in the pause, 0.3 s after your last word. If you go on speaking, it throws that away.

- **The Pi itself** needs a model, `ears.bin`, on its card. `tools/ears/get.sh ready` fetches a small one, OpenThai2.1 ASR Edge, and `./build card` puts it
  onto the card. For a real Pi 4 a larger one, Pathumma, should be the better choice: [tools/ears/](tools/ears) makes it, and says how good each one is and
  how fast by our count.
- **A computer in your network** with an Intel GPU: start [tools/speech/](tools/speech) there, and write the line that it prints into `flow.txt`.

`said` in the shell shows the last sentences, `hear FILE.wav` takes one from the card, `speech off` stops it.

## Known limits

- A plug that was only loose for a moment: the Pi may not notice, and the device stays silent. Pull it out, wait a second, and plug it in again.
  If that does not help, start the Pi anew.
- A 3 A+ has one USB socket. Switch the power off before you pull anything out of it, a microphone or a hub: otherwise the Pi can stop, and has to be
  started anew. What sits in the hub can come and go.
- Plugging things in again and again: in the emulator, on a busy computer, the Pi stopped once in some 400 times, and after about 80 times in a row it
  always has to be started anew.
- Take the SD card out only when the power is off. A 3 A+ that is running has to be started anew after that.
- A USB microphone whose clock runs a little faster than the Pi's: now and then a millisecond of its sound gets lost.
- A HAT that is broken, or does not sit well on the pins, can keep the Pi from starting. Take it off, or press it down, and switch the Pi on again.
- The GPU of the Pi does nothing here. Picture and speech to text are the work of its processor.

**How fast is it?** `times` shows how long a picture, each of its steps and the last phrase took; `times new` counts from now on. To compare two versions,
`bench flow` draws the same 300 pictures with 1, 2 and 3 cores, and `bench ears FILE.wav` writes a file from the card down ten times. Checksums say whether
the result is still the same, and a run during which the processor changed its speed does not count. In an emulator that is always so.
`bench flow 20 2:5000` makes step 2 of its pictures 5000 us longer, to see whether the numbers say so.
Whether a version has more to do than the one before shows on a busy computer, too: with `./run up --board 3a+ -icount shift=0,sleep=off` QEMU counts, and its
clock goes by the work: 1 ns for each instruction, all cores together. "a picture 41.5" in `times` then means 41.5 million. It is slow, and knows nothing about the memory of a real Pi. If `up` says that the Pi does not answer,
it runs all the same: wait a little, then `./run sh times`.
`bar on` puts a white bar on the picture that moves by the same step in each turn of the monitor: film it in slow motion, and pictures that come late show.
On a computer in the same network `tools/measure.py ADDRESS [MINUTES]` asks the Pi for so many minutes (10) and says what to try next, and `tools/board-numbers.py FOLDER ssh ADDRESS`
asks for everything at once: the log, the loops, the counters, and `bench flow` seven times.

`layer`, `gpu` and `pmu` try hardware that no emulator has. [FIRST-BOOT.md](FIRST-BOOT.md) says how, and what can go wrong.

## What others can see

- The page of the Pi (`http://ADDRESS/`) shows levels, names and the log, never sound or what was said. Nothing can be changed there.
- What the microphone hears stays in the Pi, unless you write a computer into `flow.txt` that gets the phrases (`send_to`). They go there without encryption.
- ssh is off until `flow.txt` has the key of somebody who may come in: [SSH.md](SSH.md). A new system over the network needs a line of its own, `update_key`.
- Whoever has the SD card can read the Wi-Fi password on it.

Keep the Pi in a network that you trust, and open no way to it from the internet. This is a small system that nobody from outside has examined.

## Read the code

| | |
|---|---|
| [src/pi/main.cpp](src/pi/main.cpp) | our first line of code on the Pi: memory, serial port, settings, then everything else |
| [src/pi/cores.cpp](src/pi/cores.cpp) | **the picture**: core 1 listens and leads, cores 2 and 3 help, core 0 has all the rest. As long as there is a phrase to write down, core 3 does that |
| [src/core/flow.c](src/core/flow.c), [sound.c](src/core/sound.c) | how the orb looks, and what it takes from the sound |
| [src/pi/mic.cpp](src/pi/mic.cpp), [hat.cpp](src/pi/hat.cpp), [usb.cpp](src/pi/usb.cpp) | the microphones, the HAT on the pins; keyboards, mice, and what gets plugged in |
| [src/pi/listen.cpp](src/pi/listen.cpp), [src/core/ears.c](src/core/ears.c), [phrase.c](src/core/phrase.c) | **speech to text**: where a phrase begins and ends, the model as a program in C, and the way of the text back onto the screen |
| [src/pi/net.cpp](src/pi/net.cpp), [wifi.cpp](src/pi/wifi.cpp), [web.cpp](src/pi/web.cpp), [remote.cpp](src/pi/remote.cpp), [src/core/ssh.c](src/core/ssh.c) | cable, air, the page, and ssh |
| [src/pi/update.cpp](src/pi/update.cpp), [leave.S](src/pi/leave.S), [tools/update.sh](tools/update.sh) | a new system over ssh: into the memory, from there onto the card, and back |
| [src/pi/shell.cpp](src/pi/shell.cpp), [screen.cpp](src/pi/screen.cpp), [card.cpp](src/pi/card.cpp), [log.cpp](src/pi/log.cpp) | shell, monitor, SD card, log |
| [src/pi/times.cpp](src/pi/times.cpp), [bench.cpp](src/pi/bench.cpp), [tools/measure.py](tools/measure.py), [board-numbers.py](tools/board-numbers.py) | how long everything takes |
| [src/core/loops.h](src/core/loops.h), [src/pi/loops.cpp](src/pi/loops.cpp), [tools/a53-order.py](tools/a53-order.py) | loops that exist twice: as always, and in an order of instructions for the Cortex-A53 of the 3 A+. The one for the matrices of speech to text exists a third time, for the same processor. The Pi tries them at its start and takes a new one only if it is clearly faster and gives the same result |
| [src/pi/gpu.cpp](src/pi/gpu.cpp), [src/core/v3d.c](src/core/v3d.c), [tools/gpu-check.py](tools/gpu-check.py) | two tests of the graphics hardware, and a model of it after Broadcom's guide that checks one of them. The picture does not use it |
| [src/core/](src/core) | everything that knows nothing about the Pi. The web version has the same files |
| [patches/](patches) | what we added to [Circle](https://github.com/rsta2/circle), the C++ library below all this |
| [tools/phrases/](tools/phrases) | what taught the cutter to know a voice, and [rooms.py](tools/phrases/rooms.py): soft voices and rooms that are not silent, tried on a PC |
| [tools/qemu/](tools/qemu) | what we added to QEMU: the Samson Go Mic, the ReSpeaker HAT, and what the boards need for them |

## Tests

```sh
just test       # src/core and the driver of the HAT on this computer, under sanitizers, then the fuzzers for a while
just prove      # the finished system on both emulated boards: start, sound, USB, HAT, card, crash, bench. On the Pi 4 speech, network, ssh and update, too
```

`test/live.py` opens the page of the emulated Pi in a real browser, and `test/speech.py` has the long tests of speech to text.

## Credits

- **[Circle](https://github.com/rsta2/circle) by R. Stange (rsta2)** and its contributors: the C++ library that makes programs without an operating system
  possible on the Raspberry Pi. The start of the Pi, memory, tasks, interrupts, USB, Ethernet, Wi-Fi, TCP/IP and the SD card are Circle's work here, and that of
  the projects it builds on: Linux, Plan 9, wpa_supplicant and FatFs. Without it there would be no Flow OS. Thank you!
- We use Circle 51.1.1 with changes of our own, which are in [patches/](patches). If something does not work here, please tell us first, not the author of
  Circle: it may be our mistake.
- **[QEMU](https://www.qemu.org)**: the emulated Raspberry Pi on which everything here has been tried, but for `layer`, `gpu` and `pmu`.
- **[OpenThai2.1 ASR Edge](tools/ears) by iApp Technology**: the small speech model that `tools/ears/get.sh ready` fetches.

## Licence

GPL-3.0-or-later. What else is on the card, and where its sources are: [LICENCES.md](LICENCES.md). Not a product of Raspberry Pi Ltd, Samson Technologies or
Seeed Studio.
