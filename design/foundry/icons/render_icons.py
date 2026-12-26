"""Renders the three shred-meOff icon options (icons.html#a|b|c) to PNGs with Edge, then makes small-size
previews and a contact sheet. Chosen icon: see make_ico.py."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
from render_art import EDGE
from PIL import Image
out = os.path.join(HERE, 'options'); os.makedirs(out, exist_ok=True)
for k in ['a','b','c','a-small']:
    p = os.path.join(out, f'option_{k}_1024.png')
    url = 'file:///' + os.path.join(HERE, 'icons.html').replace('\\', '/') + '#' + k
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--default-background-color=00000000',
                    '--window-size=1024,1024', '--virtual-time-budget=3000', f'--screenshot={p}', url], capture_output=True)
    print(k, Image.open(p).size)
