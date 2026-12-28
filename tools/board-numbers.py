#!/usr/bin/env python3
"""board-numbers.py FOLDER COMMAND...: asks a real Pi over ssh for everything that says how fast it is, in about six minutes. COMMAND opens a shell on the Pi, for example

    tools/board-numbers.py first-run ssh 192.168.1.50

Each answer goes into a file of FOLDER, and a summary in Markdown to the screen. It changes nothing on the card. The picture jerks while "bench" runs, and speech
to text waits. "gpu" and "layer" are not in it: they can stop the board, so somebody has to be there. Nobody should speak in the first two minutes.
QUICK=1: everything short, only to see whether it works. How it is while somebody speaks: measure.py."""
import json, os, pathlib, re, subprocess, sys, time

QUICK = bool(os.environ.get("QUICK"))
RUNS = 5                                                       # of the same work. They should agree within 2 %
folder = command = None
began = time.monotonic()


def ask(name, *words, seconds=60):
    """One command on the Pi. What it says goes into FOLDER/name.txt, whole or not"""
    at = time.monotonic()
    try:
        r = subprocess.run([*command, *words], capture_output=True, text=True, timeout=seconds)
        text = r.stdout + (f"\n[ended with {r.returncode}] {r.stderr}" if r.returncode else "")
    except subprocess.TimeoutExpired as e:
        text = (e.stdout or b"").decode(errors="replace") + f"\n[no end after {seconds} s]"
    (folder / f"{name}.txt").write_text(text, encoding="utf-8")
    print(f"{time.monotonic() - began:5.0f} s  {' '.join(words)}: {time.monotonic() - at:.1f} s, {len(text.splitlines())} lines", flush=True)
    return text


def state(name):
    text = ask(name, "state")
    try:
        return json.loads(text.strip().splitlines()[-1])
    except (ValueError, IndexError):
        sys.exit(f"the Pi does not answer: {text.strip()[-300:] or 'nothing came'}")


def ways(text):
    """Of "bench flow": each way to draw -> ms for one picture"""
    return {" ".join(m[1].split()): float(m[2]) for m in re.finditer(r"^\s*(\d+\s+\d+ x \d+\s+\w+)\s+([\d.]+) ", text, re.M)}


def show(title, text, wanted=""):
    print(f"\n**{title}**\n")
    for line in text.splitlines():
        if line.strip() and re.search(wanted, line):
            print("    " + line)


def main():
    global folder, command
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    folder, command = pathlib.Path(sys.argv[1]), sys.argv[2:]
    folder.mkdir(parents=True, exist_ok=True)
    wait = lambda seconds: time.sleep(seconds / 20 if QUICK else seconds)

    first, log = state("state-1"), ask("log-1", "log")
    for what in "mem", "ps", "usb", "net", "wifi", "mic", "loops":
        ask(what, what)
    ask("times-new", "times", "new")
    a = state("state-2")
    wait(60)
    b, quiet = state("state-3"), ask("times-quiet", "times")
    ask("pmu-1", "pmu")
    wait(20)
    counters = ask("pmu-2", "pmu")
    ask("pmu-3", "pmu", "off")
    runs = [ways(ask(f"bench-{i + 1}", "bench", "flow", "4" if QUICK else "100", seconds=600)) for i in range(RUNS)]
    loops = {}
    for which in "old", "new":
        ask(f"loops-{which}", "loops", which)
        loops[which] = ways(ask(f"bench-{which}", "bench", "flow", "4" if QUICK else "300", seconds=900))
    ask("loops-auto", "loops", "auto")                         # as it was
    last = state("state-4")
    ask("mem-2", "mem"), ask("log-2", "log"), ask("said", "said")

    screen = b["screen"]
    print(f"\n## {first['board']}, {first['version']}\n")
    print(f"- quiet: {(screen['frames'] - a['screen']['frames']) / max(.001, b['up'] - a['up']):.1f} pictures a second, {screen['ms']} ms for one, "
          f"{screen['width']}x{screen['height']}, soft parts for {screen['cell']} x {screen['cell']} pixels")
    print(f"- {b['temperature']} degrees, and {last['temperature']} after the work")
    show("trouble in the log", log, r"(?i)power|too hot|panic|assert|error|fail")
    show("the loops, as tried at the start", (folder / "loops.txt").read_text(encoding="utf-8"))
    show("where the time goes while nobody speaks", quiet)
    show("counters of the processor", counters)
    print(f"\n**bench flow**: ms for one picture, the middle of {RUNS} runs and how far they are apart; then with the old loops and with the new ones\n")
    print("| cores, soft part, where | ms | apart | old loops | new loops | new of old |\n|---|---|---|---|---|---|")
    apart = []
    for way in runs[0]:
        ms = sorted(r[way] for r in runs if way in r)
        old, new = loops["old"].get(way), loops["new"].get(way)
        apart.append(100 * (ms[-1] / ms[0] - 1))
        print(f"| {way} | {ms[len(ms) // 2]:.2f} | {apart[-1]:.1f} % | {old or '-'} | {new or '-'} | {f'{100 * new / old:.0f} %' if old and new else '-'} |")
    if not apart:
        sys.exit("bench flow has said nothing: see bench-1.txt")
    print(f"\nThe {RUNS} runs agree within {max(apart):.1f} %." + ("" if max(apart) <= 2 else " More than 2 % means that something else was at work, or that the Pi was held back."))


if __name__ == "__main__":
    main()
