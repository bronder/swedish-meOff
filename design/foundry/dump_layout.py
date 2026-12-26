"""Writes design/foundry/layout/<page>.json: the position and size (design px, on the 1200 x 880 grid) of every
control, label, panel and display on each page of reference.html. Run after changing reference.html."""
import json, os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from render_art import EDGE
url = 'file:///' + os.path.join(HERE, 'reference.html').replace('\\', '/') + '?dump=1'
html = subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--window-size=1400,1000', '--virtual-time-budget=4000', '--dump-dom', url],
                      check=True, capture_output=True).stdout.decode('utf8', 'replace')
m = re.search(r'<pre id="layout">(.*?)</pre>', html, re.S)
import html as H
data = json.loads(H.unescape(m.group(1)))
out = os.path.join(HERE, 'layout'); os.makedirs(out, exist_ok=True)
for page, items in data.items():
    json.dump({'page': page, 'designGrid': [1200, 880], 'items': items}, open(os.path.join(out, page + '.json'), 'w'), indent=0)
    print(page, len(items))
