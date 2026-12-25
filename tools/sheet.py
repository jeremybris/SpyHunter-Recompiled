"""Contact sheet of analysis/<name>-<seconds>.png. usage: sheet.py <name> [columns]"""
import sys,glob,re
from PIL import Image, ImageDraw
n=sys.argv[1]; c=int(sys.argv[2]) if len(sys.argv)>2 else 3
f=sorted((p for p in glob.glob('analysis/%s-*.png'%n) if re.search(r'-[\d.]+\.png$',p)),key=lambda p:float(re.search(r'-([\d.]+)\.png$',p)[1]))
if not f: sys.exit('no frames')
w,h=640,480; s=Image.new('RGB',(w*c,h*((len(f)+c-1)//c)))
for i,p in enumerate(f):
    im=Image.open(p).convert('RGB'); im.thumbnail((w,h)); s.paste(im,(i%c*w,i//c*h)); ImageDraw.Draw(s).text((i%c*w+6,i//c*h+4),p.split('-')[-1],fill=(255,255,0))
s.save('analysis/%s-sheet.png'%n); print(len(f),s.size)
