import sys, json, os
from PIL import Image, ImageDraw, ImageFont
root, W, H, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
img = Image.new("RGB", (W, H), (20, 24, 20)); d = ImageDraw.Draw(img, "RGBA")
fp = os.path.join(root, 'resource/fonts/DejaVuSans.ttf')
for line in sys.stdin:
    o = json.loads(line); r = o['r']
    if o['t'] == 'f': d.rectangle([r[0], r[1], r[0]+r[2], r[1]+r[3]], fill=tuple(o['c']))
    elif o['t'] == 's': d.rectangle([r[0], r[1], r[0]+r[2], r[1]+r[3]], outline=tuple(o['c']))
    elif o['t'] == 'i':
        for ext in ['', '.tga']:
            p = os.path.join(root, o['p'] + ext)
            if os.path.isfile(p):
                im = Image.open(p).convert('RGBA').resize((max(1, int(r[2])), max(1, int(r[3]))))
                img.paste(im, (int(r[0]), int(r[1])), im); break
        else: d.rectangle([r[0], r[1], r[0]+r[2], r[1]+r[3]], outline=(90, 90, 90, 255))   # missing asset
    else:
        f = ImageFont.truetype(fp, int(o['px'])); w = d.textlength(o['s'], font=f)
        x = r[0] if o['a'] == 0 else r[0] + r[2] - w if o['a'] == 2 else r[0] + (r[2] - w) / 2
        d.text((x, r[1] + (r[3] - o['px']) / 2 - 2), o['s'], font=f, fill=tuple(o['c']))
img.save(out)
