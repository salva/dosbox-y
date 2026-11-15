"""Small X11 helper for non-secret owned fixture windows only."""
import sys
from Xlib import X, display
from Xlib.ext import xtest
from PIL import Image

d = display.Display()
if sys.argv[1] == 'click':
    x, y = map(int, sys.argv[2:4])
    xtest.fake_input(d, X.MotionNotify, x=x, y=y)
    xtest.fake_input(d, X.ButtonPress, 1)
    xtest.fake_input(d, X.ButtonRelease, 1)
elif sys.argv[1] == 'snapshot':
    root = d.screen().root
    g = root.get_geometry()
    raw = root.get_image(0, 0, g.width, g.height, X.ZPixmap, 0xffffffff)
    Image.frombytes('RGB', (g.width, g.height), raw.data, 'raw', 'BGRX').save(sys.argv[2])
else:
    raise SystemExit('click X Y | snapshot PATH')
d.sync()
