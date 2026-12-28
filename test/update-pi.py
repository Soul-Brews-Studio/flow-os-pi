#!/usr/bin/env python3
"""update-pi.py 3a+|4 PART...: a new system over ssh, in an emulated Pi with the card from "./build card". Parts: tries refuse keep script speed, and cuts:
the power goes off after each single write to the card"""
import hashlib, importlib.machinery, importlib.util, os, pathlib, subprocess, sys, time
board, *parts = sys.argv[1:]
lab = pathlib.Path(__file__).resolve().parent.parent; W = lab / ".work/proof/update"; W.mkdir(parents=True, exist_ok=True); NAME = os.environ.setdefault("FLOW_OS_NAME", "flow-os-test-update")
os.environ.setdefault("FLOW_OS_VIEW", "6416"); sys.dont_write_bytecode = True
loader = importlib.machinery.SourceFileLoader("run", str(lab / "run")); pi = importlib.util.module_from_spec(importlib.util.spec_from_loader("run", loader)); loader.exec_module(pi)
image = (lab / ".work/out" / ("kernel8.img" if board == "3a+" else "kernel8-rpi4.img")).read_bytes()
VERSION = (lab / "VERSION").read_text().strip(); address = "10.0.3.15" if board == "3a+" else "10.0.2.15"
base = {"3a+": "kernel8", "4": "kernel8-rpi4"}[board]

def other(n):
    """the same system with another VERSION of the same length"""
    digits = len(VERSION) - VERSION.rindex(".") - 1; v = VERSION[:-digits] + str(n).zfill(digits); return v, image.replace(VERSION.encode(), v.encode())
def say(*a): print(f"[{time.strftime('%H:%M:%S')}]", *a, flush=True)
def ssh(*command, key="update-key", data=b"", seconds=120):
    c = pi.ssh_command(address, *command, key=key, options=("-o", "LogLevel=ERROR", "-o", "ConnectTimeout=5"))
    try: r = subprocess.run(["docker", "exec", "-i", "-u", pi.ME, NAME, *c], input=data, capture_output=True, timeout=seconds)
    except subprocess.TimeoutExpired: return 999, "timeout"
    return r.returncode, (r.stdout + r.stderr).decode(errors="replace").strip()
def try_it(data, sha=None, **more):
    net(); t = time.time(); r = ssh("try", sha or hashlib.sha256(data).hexdigest(), data=data, **more); say(f"try: exit {r[0]} after {time.time()-t:.1f} s: {r[1]}"); return r
def wait_version(v, seconds=120, up=1e9):
    t = time.time()
    while time.time() - t < seconds:
        try:
            s = pi.state()
            if s["version"] == v and s["up"] < up and s["screen"]["fps"]: return s
        except SystemExit: pass
        except Exception as e: pass
        time.sleep(1)
    raise SystemExit(f"version {v} did not come; serial:\n" + pi.serial()[-3000:])
def net(seconds=90): pi.wait_for(lambda: pi.state()["wifi" if board == "3a+" else "ethernet"]["address"], seconds, "address")
def works(tag, start=0):
    """orb, microphone, speech, network"""
    pi.wait_for(lambda: "is ready" in pi.serial()[start:], 400, "speech model"); net()
    s = pi.state(); a = s["screen"]["frames"]; m = s["mic"]["frames"]; time.sleep(2); s = pi.state()
    say(f"{tag}: version {s['version']} up {s['up']} s, orb {s['screen']['fps']} fps, {s['screen']['frames']-a} new pictures, mic {s['mic']['name']!r} {s['mic']['frames']-m} new frames, update {s['update']}")
    assert s["screen"]["frames"] > a and s["mic"]["frames"] > m
    pi.say(str(lab / "test/moon.wav")); end = time.time() + 300; text = ""
    while time.time() < end and not text: q = pi.ask("said", 60); text = q if any("\u0e00" <= c <= "\u0e7f" for c in q) else ""; time.sleep(.5)
    say(f"{tag}: said: {text.strip() or 'NOTHING'}"); assert text
    say(f"{tag}: over ssh:", ssh("net")[1].replace("\n", " | "))
def begin(**k):
    pi.rm(); pi.new("--board", board, *k.get("hat", ("--hat", "2") if board == "3a+" else ()))
    pi.inside("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "updater", "-f", "/pi/update-key")
    pi.settings(f"update_key = {(pi.RUN / 'update-key.pub').read_text().strip()}")
    pi.power_on(); pi.wait_for(lambda: pi.PROMPT in pi.serial(), 60, "shell"); wait_version(VERSION)
    if k.get("nomic", board == "3a+"): pi.qmp("device_del", id="mic"); time.sleep(1)
def log(): print(pi.ask("log", 60))
def card(): return pi.inside("mdir", "-i", "/pi/card.img@@4M", "::", check=False).stdout
def on_card(name):
    r = subprocess.run(["docker", "exec", "-u", pi.ME, NAME, "mtype", "-i", "/pi/card.img@@4M", f"::{name}"], capture_output=True)
    return r.stdout
def sha(b): return hashlib.sha256(b).hexdigest()[:12]

# ---- the power goes off in the middle of "keep". The emulator writes down each write to the card, in order: so every moment can be looked at
import struct, shutil
def logged_power_on():
    script = (lab / "tools/power-on.sh").read_text(); a = "-drive if=sd,format=raw,file=card.img"; assert a in script
    (pi.RUN / "writes.log").write_bytes(b""); (pi.RUN / "power-on.sh").write_text(script.replace(a, "-drive if=sd,driver=blklogwrites,file.driver=file,file.filename=card.img,log.driver=file,log.filename=writes.log")); os.chmod(pi.RUN / "power-on.sh", 0o755)
    import json; pi.inside("/pi/power-on.sh", pi.BOARD, *json.loads((pi.RUN / "options").read_text()), detach=True)
    while not pi.powered(): time.sleep(.05)
def writes():
    b = (pi.RUN / "writes.log").read_bytes(); n, size = struct.unpack_from("<QI", b, 16); at, out = size, []
    for _ in range(n):
        sector, count, flags, _ = struct.unpack_from("<4Q", b, at); at += size; data = b"" if flags & 4 else b[at:at + count * size]; at += len(data); out.append((sector, data))
    return [w for w in out if w[1]]
class Fat:                                              # reads a card as the firmware does, by itself
    def __init__(self, b):
        self.b = b; p = 4 << 20; bps, self.spc, res, fats = struct.unpack_from("<HBHB", b, p + 11); f, = struct.unpack_from("<I", b, p + 36); self.root, = struct.unpack_from("<I", b, p + 44)
        assert bps == 512; self.fat = p + res * 512; self.data = self.fat + fats * f * 512
    def chain(self, c, most=10**6):
        out = []
        while 2 <= c < 0x0ffffff8 and len(out) < most: out.append(c); c, = struct.unpack_from("<I", self.b, self.fat + 4 * c); c &= 0x0fffffff
        return out
    def read(self, c, n):
        out = bytearray()
        for k in self.chain(c, n // (self.spc * 512) + 1): at = self.data + (k - 2) * self.spc * 512; out += self.b[at:at + self.spc * 512]
        return bytes(out[:n])
    def folder(self):
        raw = b"".join(bytes(self.b[self.data + (k - 2) * self.spc * 512:][:self.spc * 512]) for k in self.chain(self.root)); out, long = {}, ""
        for i in range(0, len(raw), 32):
            e = raw[i:i + 32]
            if e[0] == 0: break
            if e[0] == 0xe5: long = ""; continue
            if e[11] == 15: long = (e[1:11] + e[14:26] + e[28:32]).decode("utf-16le").split("\0")[0] + long; continue
            hi, = struct.unpack_from("<H", e, 20); lo, n = struct.unpack_from("<HI", e, 26); short = e[:8].decode("latin1").rstrip() + "." + e[8:11].decode("latin1").rstrip()
            out[(long or short).lower()] = (hi << 16 | lo, n); long = ""
        return out

if __name__ == "__main__":
    try:
        begin(); "quick" in parts or works("from the card")
        if "speed" in parts:
            for n in range(1, 4):
                pi.wait_for(lambda: "helps it" in pi.serial(), 400, "speech model"); print([l for l in pi.ask("log").splitlines() if "bin" in l], open("/proc/loadavg").read().split()[0])
                if n < 3: net(); v, new = other(n); assert not try_it(new)[0]; open(pi.RUN / "serial.log", "r+b").truncate(0) if 0 else None; wait_version(v); start = pi.serial().rindex(v); full = pi.serial; pi.serial = lambda full=full, start=start: full()[start:]
        if "refuse" in parts:
            v, new = other(1)
            say("cut file"); try_it(new[:1000000], hashlib.sha256(new).hexdigest())
            say("wrong checksum"); try_it(new, "0" * 64)
            say("no checksum"); print(ssh("try", data=new)); print(ssh("try", "xyz", data=new))
            say("no kernel"); try_it(os.urandom(1000000)); try_it(b"")
            say("too long"); try_it(new + bytes(9 << 20))
            o = (lab / ".work/out" / ("kernel8.img" if board == "4" else "kernel8-rpi4.img")).read_bytes(); say("the other board"); try_it(o)
            say("the ordinary key"); try_it(new, key="ssh-key"); print(ssh("keep", key="ssh-key"), ssh("back", key="ssh-key"))
            say("a strange key"); pi.inside("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", "/pi/strange"); try_it(new, key="strange")
            say("keep, back without a try"); print(ssh("keep")); print(ssh("back")); print("serial:", pi.ask("keep"), pi.ask(f"try {'0'*64}"))
            say("the connection breaks in the middle")
            c = pi.ssh_command(address, "try", hashlib.sha256(new).hexdigest(), key="update-key")
            p = subprocess.Popen(["docker", "exec", "-i", "-u", pi.ME, NAME, *c], stdin=subprocess.PIPE); p.stdin.write(new[:500000]); p.stdin.flush(); time.sleep(3); pi.inside("pkill", "-9", "-x", "ssh", check=False); p.wait()
            time.sleep(2); works("after all that")
        if "tries" in parts:
            for n in range(1, 4):
                v, new = other(n); start = len(pi.serial()); r = try_it(new); assert r[0] == 0, r
                t = time.time(); s = wait_version(v); say(f"version {v} answers {time.time()-t:.1f} s later, up {s['up']} s"); works(f"try {n}", start)
            log(); pi.picture("seen.png"); __import__("shutil").copy(pi.RUN / "seen.png", W / f"kernel-tried-{board}.png")
            say("power switch: the old one from the card"); pi.power_off(); pi.power_on(); wait_version(VERSION); say("version", pi.state()["version"])
        if "keep" in parts:
            v, new = other(7); start = len(pi.serial()); assert not try_it(new)[0]; wait_version(v); net()
            say("too early:", ssh("keep"), "back:", ssh("back"))
            s = pi.state(); time.sleep(max(0, 64 - s["up"])); t = time.time(); say("keep:", ssh("keep"), f"{time.time()-t:.1f} s"); say("again:", ssh("keep")); print(card())
            log(); pi.power_off(); assert on_card(base + ".img") == new and on_card(base + ".old") == image; say("card: .img is the new one, .old the one before, byte by byte")
            pi.power_on(); wait_version(v); net(); say("after the power switch: version", pi.state()["version"], pi.state()["update"])
            say("back:", ssh("back")); pi.power_off(); pi.power_on(); wait_version(VERSION); pi.power_off(); assert on_card(base + ".img") == image and on_card(base + ".old") == new; print(card()); say("card as it should be")
        if "script" in parts:
            v, new = other(9); net(); (W / "kernel-new.img").write_bytes(new)
            env = {**os.environ, "SSH": f"docker exec -i -u {pi.ME} {NAME} " + " ".join(pi.ssh_command("X", key="update-key", options=("-o", "LogLevel=ERROR"))[:-1])}
            say("a kernel that is cut off"); (W / "kernel-cut.img").write_bytes(new[:900000])
            for f, more in (("kernel-cut.img", {"WAIT": "20"}), ("kernel-new.img", {})):
                r = subprocess.run([str(lab / "tools/update.sh"), address, str(W / f)], env={**env, **more}, capture_output=True, text=True); say(f"update.sh {f}: exit {r.returncode}\n{r.stdout}{r.stderr}")
                (W / f).unlink(); wait_version(VERSION if "cut" in f and r.returncode else v)
            assert r.returncode == 0; pi.power_off(); pi.power_on(); say("after the power switch:", wait_version(v)["version"])
        if "cuts" in parts:
            pi.power_off(); kernels = {n: other(n) for n in (7, 8)}; whole = {sha(image): "OLD", sha(kernels[7][1]): "V7", sha(kernels[8][1]): "V8", sha(b""): "empty"}; versions = {"OLD": VERSION, "V7": kernels[7][0], "V8": kernels[8][0]}
            names = {base + e: e for e in (".img", ".old", ".new")}
            def look(b): f = Fat(b); d = f.folder(); return f, d, {e: (whole.get(sha(f.read(*d[n])), "PART"), d[n][0]) for n, e in names.items() if n in d}
            boots = []
            for what in ("first keep", "second keep", "back"):
                start_card = pi.RUN / f"before-{len(boots)}.img"; pi.sh("cp", "--sparse=always", pi.RUN / "card.img", start_card); logged_power_on(); time.sleep(3); net()
                if what == "back": say("back:", ssh("back"))
                else:
                    v, new = kernels[7 if what == "first keep" else 8]; r = try_it(new); assert not r[0]; wait_version(v); net(); time.sleep(max(0, 64 - pi.state()["up"])); r = ssh("keep"); say("keep:", r); assert not r[0]
                pi.power_off(); w = writes(); b = bytearray(start_card.read_bytes()); last = None; intact = None
                for k in range(len(w) + 1):
                    if k: sector, data = w[k - 1]; b[sector * 512:sector * 512 + len(data)] = data
                    # What a name means depends on the table of clusters, on the folder, and on the clusters of its own file. Other writes change none of it
                    if k and k < len(w) and sector * 512 >= f.data and not any(f.data + (c - 2) * f.spc * 512 < sector * 512 + len(data) and sector * 512 < f.data + (c - 1) * f.spc * 512 for c in care): continue
                    f, d, now = look(b); care = f.chain(f.root) + [c for n in names if n in d for c in f.chain(d[n][0])]
                    if k in (0, len(w)):
                        rest = {n: sha(f.read(*x)) for n, x in d.items() if n.endswith((".txt", ".bin", ".elf", ".dat"))}
                        intact = intact or rest; assert intact == rest
                    assert now[".img"][0] in versions, (k, now)
                    if now != last: say(f"{what}, after {k} of {len(w)} writes: " + ", ".join(f"{e} {x} at {c}" for e, (x, c) in now.items())); last = now; boots.append((what, k, now, start_card, w[:k]))
                say(f"{what}: power off after each of {len(w)} writes: {base}.img is a whole kernel every time, and all other files are as before"); after = (pi.RUN / "card.img").read_bytes(); assert b == after; del after
            for what, k, now, card_then, done in boots:
                pi.sh("cp", "--sparse=always", card_then, pi.RUN / "card.img")
                with open(pi.RUN / "card.img", "r+b") as c:
                    for sector, data in done: c.seek(sector * 512); c.write(data)
                pi.power_on(); s = wait_version(versions[now[".img"][0]]); net()
                for again in range(10):                     # 255: ssh itself found no way to the Pi. An older card has no ssh.key, so the Pi makes a new one
                    r = ssh("back")
                    if r[0] != 255: break
                    say("  no connection yet:", r[1].strip().splitlines()[-1][:120]); (pi.RUN / "known_hosts").unlink(missing_ok=True); time.sleep(2)
                assert r[0] != 255; pi.power_off(); f, d, then = look((pi.RUN / "card.img").read_bytes())
                say(f"cut in {what} after {k} writes: starts as {now['.img'][0]}, {s['screen']['fps']} fps; back: {r}; then " + ", ".join(f"{e} {x}" for e, (x, c) in then.items()))
                assert ".new" not in then and then[".img"][0] in versions and (".old" not in then or (then[".old"][0] in versions and not set(f.chain(d[base + ".img"][0])) & set(f.chain(d[base + ".old"][0])))); assert r[0] or then[".old"][0] == now[".img"][0]
    except BaseException as e:
        print("FAILED", repr(e)); print(pi.serial()[-3500:]); print((pi.RUN / "qemu.log").read_text()[-1500:] if (pi.RUN / "qemu.log").exists() else ""); raise
    finally: pi.rm()
