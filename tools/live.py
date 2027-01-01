#!/usr/bin/env python3
"""Saves a visual again and again while Earshine shows it, and says how long each took to be seen.

    live.py PROGRAM SONG FOLDER [MORE OPTIONS...]

FOLDER must not exist yet; it is removed at the end. Every fourth save is a broken one, every fifth goes through another file
as some editors do it, and every seventh is written in two halves. "seen" is when the program has made it ready or says what
is wrong."""
import os, re, shutil, subprocess, sys, threading, time

program, song, folder, more = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
SAVES = 20
os.makedirs(os.path.join(folder, "live"))
path = os.path.join(folder, "live", "visual.wgsl")


def text(n, broken):
    shade = "fn shade(uv: vec2f, px: vec2f) -> vec4f { return vec4f(uv, 0.5 + 0.5 * sound.kick, 1.0); }"
    if broken:
        shade = shade.replace("0.5 +", "nothing%d +" % n)
    return '// @shader name("N%d")\n%s\n' % (n, shade)


def save(n, broken):
    t = text(n, broken).encode()
    if n % 7 == 0:
        with open(path, "wb") as f:
            f.write(t[: len(t) // 2])
            f.flush()
            time.sleep(0.2)
            f.write(t[len(t) // 2 :])
    elif n % 5 == 0:
        with open(path + "~", "wb") as f:
            f.write(t)
        for _ in range(50):
            try:
                os.replace(path + "~", path)
                break
            except PermissionError:  # Windows, while it is being read
                time.sleep(0.01)
    else:
        with open(path, "wb") as f:
            f.write(t)


save(0, False)
seconds = SAVES * 2 + 8
p = subprocess.Popen([program, song, "--volume", "0", "--session", "none", "--visuals", folder, "--visual", "glass:live", "--report", "--seconds", str(seconds)] + more,
                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
lines = []


def listen():
    for line in p.stdout:
        lines.append((time.time(), line.rstrip()))


threading.Thread(target=listen, daemon=True).start()


def seen(what, since):
    while time.time() < since + 8:
        for at, line in list(lines):
            if at >= since and what in line:
                return at - since
        time.sleep(0.005)
    return None


bad = 0
print("first after %.2f s" % (seen("(N0)", time.time() - 1) or 99))
time.sleep(2)
for n in range(1, SAVES + 1):
    broken = n % 4 == 0
    begun = time.time()
    save(n, broken)
    took = seen("nothing%d" % n if broken else "(N%d)" % n, time.time() if n % 7 == 0 else begun)
    if took is None or took > 1.0:
        bad += 1
    print("%2d %-6s %s" % (n, "broken" if broken else "good", "never" if took is None else "%.2f s" % took), flush=True)
    time.sleep(max(0.0, 2.0 - (time.time() - begun)))
p.wait()
shutil.rmtree(folder)
print("later than a second: %d of %d" % (bad, SAVES))
for at, line in lines:
    if re.match(r"gaps|memory_mb|memory_after_mb|cpu_percent|visual ", line):
        print(line)
