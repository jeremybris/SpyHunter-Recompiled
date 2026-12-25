"""Code that reads the language tables holding a text. usage: textrefs.py <xbe> <text>..."""
import sys, struct
from xbedis import Xbe
x = Xbe(sys.argv[1]); T = x.read(0x11000, 0x1195d0); secs = [(v, x.d[r:r + rs]) for v, vs, r, rs in x.s if v >= 0x15e780 and rs]
def code(v):
    p = struct.pack('<I', v); r = []; i = T.find(p)
    while i >= 0: r.append(hex(0x11000 + i)); i = T.find(p, i + 1)
    return r
for t in sys.argv[2:]:
    for v, b in secs:
        i = b.find(b'\0' + t.encode() + b'\0')
        while i >= 0:
            s = v + i + 1; print(repr(t), hex(s), 'code', code(s)); p = struct.pack('<I', s)
            for v2, b2 in secs:
                j = b2.find(p)
                while j >= 0:
                    if j % 4 == 0: print('   table entry', hex(v2 + j), 'code', code(v2 + j))
                    j = b2.find(p, j + 1)
            i = b.find(b'\0' + t.encode() + b'\0', i + 1)
