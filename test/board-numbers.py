#!/usr/bin/env python3
"""board-numbers.py: does tools/board-numbers.py read what a Pi says? With a Pi that is played: this very file, as the command that opens a shell there"""
import json, os, pathlib, re, subprocess, sys, tempfile

BENCH = """bench flow, version v1, Raspberry Pi 3 Model A+. Before: 1400 MHz, 48 degrees, held back so far 0 times for the voltage, 0 times for the heat
1280 x 720, 100 pictures each. ms for one picture:
cores  soft part  into     all   longest  porthole  voice box  = before +  step 1 + step 2 + step 3  checksum
    1     8 x 8  screen {0:7.3f}   145.899   128.956     99.283      0.239     1.472    6.622  105.788  afe7dcf5
    3     4 x 4  normal {1:7.3f}    69.126    65.789     37.813      0.194     0.698    6.235   44.674  a6eaccd0
after: 1400 MHz (from 1400 to 1400 meanwhile), 51 degrees
"""


def play(folder, words):
    """One command on the played Pi. It remembers in "folder" how often it was asked"""
    asked = folder / "asked"
    before = asked.read_text().splitlines() if asked.exists() else []
    asked.write_text("\n".join([*before, " ".join(words)]) + "\n")
    n = before.count(" ".join(words))
    if words == ["state"]:
        if (folder / "dead").exists():
            sys.exit("Connection refused")
        print(json.dumps({"version": "v1", "board": "Raspberry Pi 3 Model A+", "up": 100 + 10 * n, "temperature": 48 + n,
                          "screen": {"width": 1280, "height": 720, "frames": 600 * n, "ms": 11.5, "cell": 8}}))
    elif words[:2] == ["bench", "flow"]:
        loops = [w for w in before if w.startswith("loops ")]
        slower = {"loops old": 1.25, "loops new": 1}[loops[-1]] if loops else 1 + n / 250
        print(BENCH.format(40 * slower, 20 * slower))
    elif words == ["log"]:
        print("[   0.4] screen: 1280x720\n[   9.9] power: too little voltage")
    else:
        print(f"what {' '.join(words)} says")


def main():
    failed = 0

    def check(good, what):
        nonlocal failed
        failed |= not good
        print("ok" if good else "FAILED", what)
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        run = lambda: subprocess.run([sys.executable, "-B", pathlib.Path(__file__).resolve().parent.parent / "tools/board-numbers.py", t / "out", sys.executable, "-B", __file__, t],
                                     capture_output=True, text=True, env={**os.environ, "QUICK": "1"})
        r = run()
        said = r.stdout[r.stdout.find("##"):]
        check(r.returncode == 0 and "Raspberry Pi 3 Model A+, v1" in said, "it asks everything, and says which board and which version")
        check("60.0 pictures a second, 11.5 ms" in said, "600 pictures more in 10 s are 60 a second")
        check("48 degrees" not in said and "50 degrees, and 51 after the work" in said, "how warm, before and after the work")
        check(re.search(r"\| 1 8 x 8 screen \| 40\.32 \| 1\.6 % \| 50\.0 \| 40\.0 \| 80 % \|", said) is not None, "the middle of five runs, how far they are apart, old and new loops")
        check("agree within 1.6 %.\n" in said, "five runs that agree within 2 % are good")
        check("too little voltage" in said and "screen: 1280x720" not in said, "of the log only the trouble")
        asked = (t / "asked").read_text().splitlines()
        check([w for w in asked if w.startswith("loops ")] == ["loops old", "loops new", "loops auto"], "the Pi chooses its loops itself again afterwards")
        check(len(list((t / "out").glob("*.txt"))) == len(asked), "each answer has a file of its own")
        (t / "dead").touch()
        r = run()
        check(r.returncode != 0 and "does not answer" in r.stderr and "Traceback" not in r.stderr, "a Pi that does not answer: it says so")
    sys.exit(failed)


if len(sys.argv) > 2:
    play(pathlib.Path(sys.argv[1]), sys.argv[2:])
else:
    main()
