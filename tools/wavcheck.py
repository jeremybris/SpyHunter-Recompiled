# Loudness of a sound capture's mix.wav second by second. usage: python -P tools/wavcheck.py <wav>
import struct, sys, array, math
b = open(sys.argv[1], 'rb').read(); i = 12
while i < len(b):
    n = struct.unpack_from('<I', b, i + 4)[0]
    if b[i:i+4] == b'fmt ': tag, ch, rate, _, _, bits = struct.unpack_from('<HHIIHH', b, i + 8)
    if b[i:i+4] == b'data': d = b[i+8:i+8+n]
    i += 8 + n + (n & 1)
a = array.array('f' if bits == 32 else 'h'); a.frombytes(d[:len(d) // a.itemsize * a.itemsize]); k = 1 if bits == 32 else 32768
print(sys.argv[1], ch, 'ch', rate, 'Hz', bits, 'bit', round(len(a) / ch / rate, 1), 's; peak', round(max(max(a), -min(a)) / k, 3), 'at full scale:', sum(1 for x in a if abs(x) >= 0.999 * k))
row = []
for s in range(0, len(a), ch * rate):
    p = a[s:s + ch * rate:7]; row.append(round(20 * math.log10(max(1e-5, math.sqrt(sum(x * x for x in p) / max(1, len(p))) / k))))
print('dB per second:', *row)
