# How far flashes on the screen are from the kicks that are heard.
# usage: on_beat.py WATCH.txt REPORT.txt KICKS.txt
#   WATCH   from screen_watch.py or win_watch.exe: two times in ns, and a brightness
#   REPORT  what `earshine FOUR.wav --volume 0 --report --visual glass:flash` said, for its lines "clock NS POSITION RATE"
#   KICKS   from beat_song: seconds
# The visual "Flash" is tools/flash.wgsl, put into the folder `visuals` beside the program.
import bisect, sys

watch = [tuple(map(float, l.split())) for l in open(sys.argv[1])]
clock = [tuple(map(float, l.split()[1:])) for l in open(sys.argv[2], errors="replace") if l.startswith("clock ")]
kicks = [float(l) for l in open(sys.argv[3])]
clock = [(ns, at / hz) for ns, at, hz in clock if at > 0]
settled = sorted(v for t, _, v in watch if t > watch[0][0] + 5e9)  # once the windows are open
middle = (settled[0] + settled[-1]) / 2

def when(second):  # the clock's time at which this second of the song is heard
    i = min(max(bisect.bisect([s for _, s in clock], second), 1), len(clock) - 1)
    (a, x), (b, y) = clock[i - 1], clock[i]
    return a + (second - x) * (b - a) / (y - x)

for column, name in ((0, "as the watcher got it"), (1, "as the screen's owner says")):
    rises = [w[column] for v, w in zip(watch, watch[1:]) if v[2] < middle <= w[2]]
    off = []
    for k in kicks:
        t = when(k)
        if not (watch[0][0] + 5e9 < t < watch[-1][0] - 1e9 and clock[0][0] < t < clock[-1][0]): continue
        off.append(min(((r - t) / 1e6 for r in rises), key=abs, default=1e9))
    off.sort()
    n = len(off)
    seen = [x for x in off if abs(x) < 150]
    if not seen: print("no flash was seen"); break
    print(f"{name}: {len(seen)} of {n} kicks seen, middle {seen[len(seen)//2]:.1f} ms, 95 of 100 from {seen[len(seen)//40]:.1f} to {seen[-1-len(seen)//40]:.1f}, "
          f"{100 * sum(abs(x) <= 20 for x in off) // n} of 100 within 20 ms")
