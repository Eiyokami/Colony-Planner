"""Level ladder preview: python3 -I ladder.py RENDERDIR id frame out.png"""
import sys, os
from PIL import Image, ImageDraw, ImageFont
rd, sid, fr, out = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
ims = [Image.open(f'{rd}/{sid}@{L}/0_{int(fr):02d}.png') for L in range(1, 11)]
bb = [i.getbbox() for i in ims]
x0 = min(b[0] for b in bb); y0 = min(b[1] for b in bb); x1 = max(b[2] for b in bb); y1 = max(b[3] for b in bb)
ims = [i.crop((x0, y0, x1, y1)) for i in ims]
w, h = ims[0].size; cols = 5
c = Image.new('RGBA', (w * cols, (h + 40) * 2), (128, 92, 58, 255)); d = ImageDraw.Draw(c)
f = ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'fonts', 'TitilliumWeb-SemiBold.ttf'), 26)
for k, im in enumerate(ims):
    x, y = (k % cols) * w, (k // cols) * (h + 40)
    c.alpha_composite(im, (x, y + 40)); d.text((x + 12, y + 4), f'Level {k + 1}', font=f, fill=(255, 255, 255, 255))
c.convert('RGB').save(out)
