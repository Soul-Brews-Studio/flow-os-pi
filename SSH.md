# ssh: the shell of the Pi from another computer

The shell and the log, from any computer in your network that has `ssh`. It is off until you name a key that may come in.

1. On your computer: `ssh-keygen -t ed25519`, if there is no file `.ssh/id_ed25519.pub` in your home folder yet. Of the two files that it makes, the one
   with `.pub` is for others, and the other one never leaves your computer.
2. Write the line in that `.pub` file into `flow.txt` on the card, up to four of them: `ssh_key = ssh-ed25519 AAAA... you@laptop`. Start the Pi again.
3. `ssh ADDRESS`. Any user name is right. The first time, `ssh` shows a fingerprint and asks whether this is the right computer: the same one stands
   in the log on the Pi's own screen (F1) and at its serial port. `http://ADDRESS/log` has it too, but if somebody in your network pretends to be this Pi,
   that page may be theirs as well. A new card has a new key: `ssh` then says `REMOTE HOST IDENTIFICATION HAS CHANGED`, and `ssh-keygen -R ADDRESS`
   lets you in again.

| | |
|---|---|
| `ssh ADDRESS` | the shell, with the log as it is written. `exit` or Ctrl-D ends it, Ctrl-C stops `record`, `hear` and `bench` |
| `ssh ADDRESS log` | the answer of one command and nothing else, for a file or another program: `ssh ADDRESS state \| jq .speech` |
| `printf 'mic\nmem\n' \| ssh ADDRESS` | several commands |

The exit status is 0, or 127 if there is no such command, or 1 if `try`, `keep` or `back` (see below) did not work. As long as somebody is logged in, the
second line on the screen says who, unless the text is switched off (key H). Eight connections fit at the same time.

## A new system, without taking the card out

This needs a line of its own in `flow.txt`, `update_key = ssh-ed25519 AAAA... you@laptop`: whoever has that key can put any program into the Pi. Then, after
`./build`:

```sh
tools/update.sh ADDRESS
```

The Pi first starts the new system from its memory (`try`), and nothing gets written to the card: if the new one does not answer, the power switch brings the
old one back. Nobody has to go there for that, either. The watchdog of the chip starts the Pi again, with the old one, 15 seconds after the new one hangs, and
the new one gives up by itself if it shows no pictures for a minute, or if nobody comes in with that key within five minutes. When the new one has shown
pictures for a minute, it writes itself onto the card (`keep`). The one before it stays there as `kernel8.old`, on a Pi 4 as `kernel8-rpi4.old`:
`ssh ADDRESS back` and then `ssh ADDRESS reboot` take it again. The power may go off at any moment of that: one whole system is always on the card.

Without a network: copy only `kernel8.img` (3 A+) or `kernel8-rpi4.img` (Pi 4) from `.work/out` onto the card. `flow.txt` and the model stay as they are.

So far only the emulator has shown this, for a 3 A+ with the model of its Wi-Fi chip that is not part of this repository. For the first time on a real
board take `TRY=1 tools/update.sh ADDRESS`: it only tries.

## What it does not do

There are no passwords, no other kinds of keys, no copying of other files (scp, sftp) and no forwarding of ports. Clients need the encryption
`chacha20-poly1305@openssh.com`: OpenSSH, PuTTY, dropbear and asyncssh have it, paramiko 3.5 has not.

## How safe it is

- The cryptography is not ours. It is from [Monocypher](https://monocypher.org), [mlkem-native](https://github.com/pq-code-package/mlkem-native) and
  wpa_supplicant. If the client knows ML-KEM (OpenSSH 9.9 and later), the connection is also safe from somebody who records it today and has a quantum
  computer one day.
- The server around it is ours ([src/core/ssh.c](src/core/ssh.c), [src/pi/remote.cpp](src/pi/remote.cpp)), and nobody from outside has examined it. Keep the
  Pi in your own network, and open no way to it from the internet.
- Whoever has one of the keys in `flow.txt` can do everything in the shell that you can: read what was said, record, start the Pi again.
- The log says who came in: the name that stands behind the key in `flow.txt`, and the address. Everybody in the network can read it at `/log`. You can change
  that name to any other one. The log has only letters from a to z: others show as `?`, and a name with none of them as `key 1`.
- Whoever has the key of `update_key` can replace the whole system. Without that line nobody can, also not with an ordinary key.
- Whoever has the SD card can read the Pi's own key in `ssh.key`: with that one another computer could pretend to be this Pi. The shell and the page do not
  show it. To get a new key, delete that file.
