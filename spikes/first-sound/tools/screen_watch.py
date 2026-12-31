# THROWAWAY SPIKE. Records a Mutter virtual display: when each frame appeared, and how bright it was.
# usage: screen_watch.py SECONDS OUT.txt [FRAME.raw]   (saving a frame slows the recording)
# each line: arrival ns, compositor's own time ns, brightness
import sys, time
import gi
gi.require_version("Gst", "1.0")
from gi.repository import Gio, GLib, Gst

secs, out, raw = float(sys.argv[1]), sys.argv[2], (sys.argv[3:] or [None])[0]
Gst.init(None)
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
def call(path, iface, method, args=None):
    return bus.call_sync("org.gnome.Mutter.ScreenCast", path, "org.gnome.Mutter." + iface, method, args, None, 0, 5000, None)
session = call("/org/gnome/Mutter/ScreenCast", "ScreenCast", "CreateSession", GLib.Variant("(a{sv})", ({},))).unpack()[0]
stream = call(session, "ScreenCast.Session", "RecordMonitor", GLib.Variant("(sa{sv})", ("", {}))).unpack()[0]
loop, rows, state = GLib.MainLoop(), [], {}
def ready(c, s, p, i, sig, args):
    node = args.unpack()[0]
    pipe = Gst.parse_launch(f"pipewiresrc name=src path={node} always-copy=true ! tee name=t "
        "t. ! queue ! videoconvert ! videoscale method=bilinear ! video/x-raw,format=GRAY8,width=64,height=36 ! appsink name=small emit-signals=true sync=false "
        + ("t. ! queue leaky=downstream max-size-buffers=1 ! videoconvert ! video/x-raw,format=RGB ! appsink name=big max-buffers=1 drop=true sync=false" if raw else ""))
    pipe.use_clock(Gst.SystemClock.obtain())
    arrived = []
    pipe.get_by_name("src").get_static_pad("src").add_probe(Gst.PadProbeType.BUFFER, lambda pad, info: (arrived.append(time.monotonic_ns()), Gst.PadProbeReturn.OK)[1])
    def small(sink):
        b = sink.emit("pull-sample").get_buffer()
        d = b.extract_dup(0, b.get_size())
        rows.append((arrived[len(rows)], b.pts + pipe.get_base_time(), sum(d) / len(d)))
        return Gst.FlowReturn.OK
    pipe.get_by_name("small").connect("new-sample", small)
    state["pipe"] = pipe
    pipe.set_state(Gst.State.PLAYING)
    print("watching", flush=True)
bus.signal_subscribe(None, "org.gnome.Mutter.ScreenCast.Stream", "PipeWireStreamAdded", stream, None, 0, ready)
call(session, "ScreenCast.Session", "Start")
def keep():
    s = state["pipe"].get_by_name("big").emit("try-pull-sample", 0)
    if s:
        b, c = s.get_buffer(), s.get_caps().get_structure(0)
        open(raw, "wb").write(b"%d %d\n" % (c.get_value("width"), c.get_value("height")) + b.extract_dup(0, b.get_size()))
if raw: GLib.timeout_add(int(secs * 600), lambda: (keep(), False)[1])
GLib.timeout_add(int(secs * 1000), lambda: (loop.quit(), False)[1])
loop.run()
state["pipe"].set_state(Gst.State.NULL)
open(out, "w").write("".join(f"{t} {p} {v:.3f}\n" for t, p, v in rows))
