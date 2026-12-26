"""Builds Source/UI/icon/shred-meoff.ico (+ PNGs) from an icon option. Usage: python make_ico.py [a|b|c]
16/24/32 px use the simplified "-small" render when one exists (thicker arc, bigger knob)."""
import os, struct, sys, io
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', '..', 'Source', 'UI', 'icon'); os.makedirs(OUT, exist_ok=True)
k = sys.argv[1] if len(sys.argv) > 1 else 'a'
big = Image.open(os.path.join(HERE, 'options', f'option_{k}_1024.png')).convert('RGBA')
sp = os.path.join(HERE, 'options', f'option_{k}-small_1024.png')
small = Image.open(sp).convert('RGBA') if os.path.exists(sp) else big
entries = []
for s in (16, 24, 32, 48, 64, 128, 256):
    im = (small if s <= 32 else big).resize((s, s), Image.LANCZOS)
    b = io.BytesIO(); im.save(b, 'PNG', optimize=True); entries.append((s, b.getvalue()))
    im.save(os.path.join(OUT, f'shred-meoff-{s}.png'))
big.resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, 'shred-meoff-512.png'), optimize=True)
data = struct.pack('<HHH', 0, 1, len(entries)); off = 6 + 16 * len(entries); blobs = b''
for s, png in entries:
    data += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(png), off + len(blobs)); blobs += png
open(os.path.join(OUT, 'shred-meoff.ico'), 'wb').write(data + blobs)
print('wrote', os.listdir(OUT))
