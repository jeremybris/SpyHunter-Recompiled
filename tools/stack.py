# Several runs' contact sheets one under the other, at half size. usage: python -P tools/stack.py <out> <name> ...
import sys
from PIL import Image
im = [Image.open(f'analysis/{n}-sheet.png').convert('RGB') for n in sys.argv[2:]]
im = [i.crop((0, 0, i.width, i.height)).resize((i.width // 2, i.height // 2)) for i in im]
o = Image.new('RGB', (max(i.width for i in im), sum(i.height for i in im)))
y = 0
for i in im: o.paste(i, (0, y)); y += i.height
o.save(f'analysis/{sys.argv[1]}.png')
