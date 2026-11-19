"""X11 handshake probe, no application or native guest access."""
import ctypes as C
import sys

if len(sys.argv) != 2 or sys.argv[1] not in ('allow','deny'):
    raise SystemExit(2)
# The parent checks identity and inherited FDs while this exact helper waits.
# No X operation before release; EOF is a refusal.
if sys.stdin.buffer.read(2) != b'X':
    raise SystemExit(2)
x = C.CDLL('/usr/lib/x86_64-linux-gnu/libX11.so.6')
x.XOpenDisplay.argtypes = [C.c_char_p]
x.XOpenDisplay.restype = C.c_void_p
for name in ('XCloseDisplay', 'XDefaultScreen'):
    getattr(x,name).argtypes = [C.c_void_p]
x.XSync.argtypes = [C.c_void_p, C.c_int]
d = x.XOpenDisplay(b':292')
if d:
    x.XSync(d, 0)
    x.XCloseDisplay(d)
raise SystemExit(0 if bool(d) == (sys.argv[1] == 'allow') else 1)
