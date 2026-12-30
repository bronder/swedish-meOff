"""Writes each pedal's dimmed twin (pedal_X_off.png): the same body, darker and with less colour, for when the pedal is bypassed.
    python tools/pedal_art/make_off_versions.py <folder with pedal_*.png>"""
import sys, glob, os
from PIL import Image, ImageEnhance
folder = sys.argv[1]
for p in glob.glob(os.path.join(folder, 'pedal_*.png')):
    if p.endswith('_off.png'):
        continue
    im = Image.open(p).convert('RGBA')
    a = im.getchannel('A')
    rgb = im.convert('RGB')
    rgb = ImageEnhance.Color(rgb).enhance(0.45)
    rgb = ImageEnhance.Brightness(rgb).enhance(0.5)
    out = rgb.convert('RGBA')
    out.putalpha(a)
    out.save(p[:-4] + '_off.png')
    print('wrote', os.path.basename(p)[:-4] + '_off.png')
