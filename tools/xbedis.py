"""Disassembles [from, to) by the section table. usage: xbedis.py <xbe> <from> <to> [<from> <to> ...]"""
import sys, struct, capstone
class Xbe:
    def __init__(self, path):
        self.d = d = open(path, 'rb').read()
        n = struct.unpack_from('<I', d, 0x11c)[0]; h = struct.unpack_from('<I', d, 0x120)[0] - 0x10000
        self.s = [struct.unpack_from('<5I', d, h + i * 0x38)[1:] for i in range(n)]
    def off(self, va):
        for v, vs, r, rs in self.s:
            if v <= va < v + rs: return r + va - v
    def read(self, va, n): o = self.off(va); return self.d[o:o + n]
def dis(x, a, b):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata = True
    return md.disasm(x.read(a, b - a), a)
if __name__ == '__main__':
    x = Xbe(sys.argv[1]); a = [int(v, 16) for v in sys.argv[2:]]
    for lo, hi in zip(a[::2], a[1::2]):
        print('---- %X' % lo)
        for i in dis(x, lo, hi): print('%X %s %s' % (i.address, i.mnemonic, i.op_str))
