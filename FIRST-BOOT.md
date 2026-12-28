# The first boot on a real Raspberry Pi

A 3 A+ with the ReSpeaker HAT V2.0 has started and shown the orb on 28 December 2026. All the rest has only run in QEMU, with a microphone, a HAT and a Wi-Fi
chip that are models which we wrote ourselves. This is the order in which to look, and what each sign means. The same card starts a Raspberry Pi 4 Model B
and a Raspberry Pi 3 Model A+.

## Before

- **Only for a Pi 4: update the boot EEPROM** with Raspberry Pi Imager (Misc utility images, Bootloader). USB chips with firmware older than `0138C0`
  sometimes lose a hub. Linux works around that, we do not. **And the monitor goes into the HDMI socket next to the power socket.** The other one stays
  dark.
- **Only for a 3 A+: write your Wi-Fi into `flow.txt`**, name, password and country. It has no socket for a cable, so without these lines there is no page and
  no log in a browser. Its one USB socket takes the microphone alone, or a hub with keyboard and microphone.
- **A heat sink or a small fan.** Three cores draw all the time. Without one a Pi 4 reaches 80 degrees, gets slower, and the picture gets coarser. A 3 A+
  goes from 1400 to 1200 MHz at 60 degrees, and that is normal.
- A serial cable on GPIO 14 and 15 (115200 baud, 8N1) shows the log and the shell. F1 on a USB keyboard shows the same on the screen.
  As soon as it has an address, a browser shows the log at `http://ADDRESS/log`.
- For the first try, change `config.txt` on the card: take out `disable_splash=1`, and the `#` before `uart_2ndstage=1`. A rainbow on the screen then
  means that the firmware runs, and the serial port shows what it says.

## If there is no picture

| Green LED | Means |
|---|---|
| 3 short | it cannot start from this card |
| 4 short | `start4.elf` (Pi 4) or `start.elf` (3 A+) not found |
| 7 short | the kernel is not found |
| 2 long, 1 short | the partition is not FAT |

A red LED that is off or flickers: the power supply is too weak. Then the processor stays at 600 MHz as well.

A rainbow, but no line `flow-os-pi on a Raspberry Pi ..., ... MB, version ...` on the serial port: our program or the serial cable.

## Step by step

1. **Log: `screen: 1280x720, 3 pages, monitor with 60 Hz`.** "1 pages" means that it will flicker. Black bars at the sides are normal. Blue and gold
   exchanged: the order of the colours is wrong.
   Then `screen: 16683 us for a turn of the monitor. Line counter 1 says when one begins`: the Pi sees where the monitor is. If it says `The clock says when
   one begins`, all goes well, too, but about once a minute a picture stays one turn too long.
2. **`ps` and `mem` in the shell**, at once and again after 10 minutes. Coarse and below 1500 MHz (3 A+: 1200): too warm, or a weak power supply; the
   log says which. Coarse from the start: normal on a 3 A+; on a Pi 4 the memory is slower than we thought.
3. **`usb`** shows hub, microphone, keyboard and mouse. Something is missing after power-on, but not after plugging it in again: write
   `usbpowerdelay=1000` into a file `cmdline.txt` on the card. Then **`mic` twice, 10 seconds apart**: the number of frames must grow by about
   480,000. Fewer means lost packets.
4. **`record 60 x.wav`**, and listen to it on another computer. Regular clicks: the clock of the microphone runs faster than that of the Pi, and each
   click is a millisecond that got lost. How many are there in a minute? Then pull the microphone out, wait a second, plug it in again (on a 3 A+
   only if it sits in a hub: "Known limits" in the README), and press its volume buttons. What the microphone's own volume is after power-on, nobody sets:
   is the level in `mic` fine for a voice?
   **The ReSpeaker HAT:** the log says `hat: ReSpeaker 2-Mics Pi HAT V1 (WM8960)` or `V2.0 (TLV320AIC3104)`, or why there is none. Start
   without a USB microphone: `mic` shows the HAT. Tap on one of its two microphones, then on the other, while `record 10 y.wav` runs:
   on the left you must hear the one that is marked MIC1 (or L). Its button changes the look. The lights stay dark in silence.
   **Speech to text**, if `ears.bin` is on the card, and perhaps `words.bin`: the log says how big they are and when they are ready. Say a
   sentence, and look at the time that stands next to its text: that is the number that no emulator could tell us. Is the picture as smooth as
   before while it thinks? Then `ps`, and the temperature in `mem`, after ten sentences in a row. The same with the HAT, from two metres away.
5. **A mouse and a keyboard**, for some minutes. Something about an over-current in the log: what hangs on the sockets draws more than they give.
   Take it out, and start the Pi again.
6. **The card:** its size stands in the log. Record once more while a computer loads the Pi's page again and again, over cable and Wi-Fi. On a 3 A+ the
   card and the Wi-Fi chip hang on two controllers of the same kind: does the one go on while the other works?
7. **Cable** (Pi 4)**:** an address by DHCP, and a `ping` from another computer that goes on while the Wi-Fi starts.
8. **Wi-Fi:** `wifi` shows the state. `NEEDS wifi_country IN flow.txt`: write your country there, in two letters. `THE CHIP DOES NOT START`: the Pi tries
   that only once, so switch it off and on. If it says so again, look at the log. `can't find brcmfmac43456-sdio.bin` there means that this board has the
   other Wi-Fi chip, whose files are not on the card.
9. **ssh**, with a line `ssh_key` in `flow.txt` ([SSH.md](SSH.md) says how). The log says `ssh: on. The key of this Pi is SHA256:...`. If it says
   `ssh: off, because the hardware gives no random numbers`, or if nothing goes on at this point, it is the generator in the chip: that one was only
   tried in the emulator. `ssh ADDRESS log` from another computer, over cable and Wi-Fi: how long does it take? In the emulator it is about half a
   second. Then `ssh ADDRESS`, and speak a sentence while you type: does the orb go on as before? After `reboot` your computer must not complain that
   the Pi has another key.
    **A new system over ssh,** with a line `update_key` in `flow.txt`: `TRY=1 tools/update.sh ADDRESS` starts it from the memory. Does the picture come back, and do
    microphone, Wi-Fi and USB work as before? Then switch the power off and on: the old one must be there again. Then once more, and `crash` in
    the new one: after 15 seconds the old one must come back by itself. That is the watchdog of the chip. Without `TRY=1` the new one stays. So far
    only the emulator has shown that everything is found again without the power going off.
10. **The monitor switched on after the Pi**, and another one, for example with 4K. If the picture is only 640x480, set `hdmi_group` and `hdmi_mode`
    in `config.txt`.
11. **`reboot`, and power off and on, 5 times each** with everything plugged in. Is everything found each time? Then `crash`: the monitor must show
    the last lines of the log, and the serial port the reason.
12. **Numbers.** With `ssh`, or on the serial port, so that they are safe: `ssh ADDRESS times > times.txt` after some minutes, then `bench flow`, and `bench ears
    x.wav` with a file of yours from the card. The last line of each says whether the run counts. `loops` shows which loops the Pi has taken. `bar on`, and
    film the monitor in slow motion: uneven steps are late pictures. `bar on 50` asks for each new picture in the middle of a turn: if the bar breaks into two,
    the firmware does not wait for the end of a picture. `bar off` ends it.
13. **Hardware that no emulator has,** at the very end, one after the other, and please copy all that they say. `layer`: does a small moving picture with
    sharp letters lie over ours? `layer off`, or a minute, takes it away. `gpu` (3 A+): the 3D part fills a page and draws a triangle. `pmu`: if the firmware
    forbids the counters inside of the processor, the system stops at that moment, and only the power switch helps.
14. **One night.** Does the orb still move with the voice in the morning, and does it answer in the network?

Please [tell us](https://github.com/Soul-Brews-Studio/flow-os-pi/issues) how it went, also if all of it worked: which board, how many pictures a second, and
what the log says at each step that goes wrong. `log` in the shell shows its last 256 lines, and `ssh ADDRESS log > log.txt` puts them into a file. Your Wi-Fi's
name and the Pi's address may be in it: take them out before you post it.
