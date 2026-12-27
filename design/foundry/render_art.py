"""
Renders the Foundry art (PNG) from the same CSS the visual reference uses.

    python design/foundry/render_art.py

What it does: builds one sheet page (_sheet.html) with every asset placed on a
transparent background, has Edge (headless) screenshot it at 2x, then cuts the
sheet into Source/UI/art/*.png and writes Source/UI/art/art_manifest.json.

Every asset is drawn at its design size (the 1200 x 880 grid) and saved at 2x.
`pad` is the extra margin (design px) around the asset that holds its shadow
or glow; the image is (w + 2*pad) x (h + 2*pad) design px, so at 2x it is
2*(w + 2*pad) pixels wide. To draw one: place the image at the asset's top-left
minus pad, and scale by (design size / master size).

Nine-slice assets (`slice` in the manifest) stretch the middle; the corners keep
their size. The slice is in design px from the asset edge, not the image edge.
"""
import json, os, subprocess, sys, shutil
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
THEME = next((a.split('=',1)[1] for a in sys.argv[1:] if a.startswith('--theme=')), None)   # e.g. --theme=mix -> themes/mix.css, written to Source/UI/art_mix
OUT = os.path.join(ROOT, 'Source', 'UI', 'art_' + THEME if THEME else 'art')
SHEET = os.path.join(HERE, '_sheet.html')
SHOT = os.path.join(HERE, '_sheet.png')
SCALE = 2
EDGE = None
for base in (r'C:\Program Files (x86)\Microsoft\Edge\Application', r'C:\Program Files\Microsoft\Edge\Application'):
    if os.path.isdir(base):
        for d in sorted(os.listdir(base), reverse=True):
            c = os.path.join(base, d, 'msedge.exe')
            if os.path.exists(c):
                EDGE = c
                break
    if EDGE:
        break

PEDALS = {'comp': '#2d7aa6', 'boost': '#c2402a', 'drive': '#e08a1e', 'delay': '#2f8f60', 'reverb': '#7a58c4'}
ICONS = {
 'in': '<path d="M3 12h6"/><circle cx="13" cy="12" r="4"/>',
 'out': '<circle cx="11" cy="12" r="4"/><path d="M15 12h6"/>',
 'comp': '<path d="M3 5h18M3 19h18"/><path d="M3 12h4l2-4 3 8 3-8 2 4h4"/>',
 'boost': '<path d="M12 19V6M6 11l6-6 6 6"/>',
 'drive': '<path d="M3 15l3-8h5l2 10h5l3-6"/>',
 'amp': '<circle cx="12" cy="12" r="8"/><path d="M12 12l3-5"/>',
 'cab': '<rect x="5" y="3" width="14" height="18" rx="2"/><circle cx="12" cy="14" r="4"/><circle cx="12" cy="7" r=".8"/>',
 'eq': '<path d="M6 4v16M12 4v16M18 4v16"/><path d="M4 9h4M10 15h4M16 8h4"/>',
 'delay': '<circle cx="6" cy="12" r="2"/><circle cx="12" cy="12" r="2" opacity=".65"/><circle cx="18" cy="12" r="2" opacity=".35"/>',
 'reverb': '<circle cx="12" cy="12" r="2"/><circle cx="12" cy="12" r="6" opacity=".7"/><circle cx="12" cy="12" r="10" opacity=".4"/>',
}

# id, w, h, pad, html (placed at left:pad top:pad inside the cell), extra manifest keys
A = []
def add(id, w, h, pad, html, **kw):
    A.append(dict(id=id, w=w, h=h, pad=pad, html=html, **kw))

# --- shared ---
add('knob_body', 256, 256, 40,
    '<div class="kb" style="--s:256px;cursor:default"><div class="well"></div><div class="metal"><div class="knurl"></div><div class="cap"></div></div></div>',
    note='Knob without arc or pointer. Draw the arc ring and the pointer in code on top.')
add('window_bg', 1200, 880, 0, '<div class="mock" style="position:absolute;inset:0"></div>', opaque=True,
    note='Whole window background: black, the ember glow at top and bottom, fine grain.')
add('plate_bg', 1144, 588, 60,
    '<div class="plate" style="left:0;top:0;right:auto;bottom:auto;width:1144px;height:588px"><div class="brush"></div>'
    '<i class="screw" style="left:14px;top:14px;--r:20deg"></i><i class="screw" style="right:14px;top:14px;--r:70deg"></i>'
    '<i class="screw" style="left:14px;bottom:14px;--r:-30deg"></i><i class="screw" style="right:14px;bottom:14px;--r:50deg"></i></div>',
    note='The brushed faceplate every page sits on (amp, EQ, tuner, metronome, cab lower half).')
add('chain_bg', 1144, 118, 24, '<div class="chain" style="left:0;top:0;right:auto;width:1144px"></div>',
    note='The recessed rail behind the chain strip. Tiles and wires are drawn on top.')
add('tile', 98, 92, 24, '<div class="tile" style="cursor:default"></div>', note='Chain tile, normal.')
add('tile_selected', 98, 92, 48, '<div class="tile sel" style="cursor:default"></div>',
    note='Chain tile, selected: lifted 3 px, ember rim and glow. Already includes the ember underline.')
add('preset_bar_bg', 1144, 50, 30, '<div class="pbar" style="left:0;top:0;bottom:auto;right:auto;width:1144px"></div>', slice=22)
add('glass', 160, 120, 20, '<div class="glass" style="width:160px;height:120px"></div>', slice=26,
    note='Recessed glass window (graphs, readouts, tuner, beat lamps).')
add('selbox', 160, 44, 14, '<div class="sel-box" style="width:160px"></div>', slice=18, note='Drop-down field. Draw text and the small arrow in code.')
for st, cl in (('normal', ''), ('on', 'on'), ('disabled', 'dis')):
    add('button_' + st, 120, 38, 20, f'<span class="btn {cl}" style="width:120px"></span>', slice=16,
        note='Text button. Draw the label in code. Also used (shorter, 32 px) for small buttons.')
add('pad_normal', 176, 74, 28, '<div class="pad" style="width:176px"></div>', slice=30, note='Channel select pad. Draw the number and name in code.')
add('pad_selected', 176, 74, 40, '<div class="pad sel" style="width:176px"></div>', slice=30)
add('screw', 15, 15, 8, '<i class="screw" style="position:relative;display:block;--r:35deg"></i>')
add('brand_orb', 26, 26, 28, '<div class="brand" style="margin:0;display:block"><i style="display:block"></i></div>', note='The ember orb in the wordmark.')
add('fader_thumb', 36, 44, 26, '<div class="fader"><div class="track" style="width:36px;height:44px;background:none;box-shadow:none"><div class="thumb" style="top:50%"></div></div></div>',
    note='EQ fader cap. The ember line is part of the image.')
add('cab_front', 1144, 156, 0, '<div class="front" style="left:0;top:0;right:auto;width:1144px"></div>', note='Grille cloth on the cab page, without speakers.')
add('cab_panel', 1144, 150, 20, '<div class="cabpanel" style="left:0;top:0;right:auto;width:1144px"></div>', slice=24)
add('speaker', 120, 120, 40, '<div class="spk" style="left:0;top:0;--g:0"></div>',
    note='Speaker with no glow. Draw the ember glow behind and on the dust cap in code from the blend knob.')

# --- pedals ---
for pid, col in PEDALS.items():
    w = 520 if pid == 'delay' else 400
    cls = 'pedal wide' if pid == 'delay' else 'pedal'
    jx = 100 if pid == 'delay' else 80
    add('pedal_' + pid, w, 578, 120,
        f'<div class="{cls}" style="--c:{col};left:0;top:0;margin:0;width:{w}px"><div class="brush"></div>'
        f'<i class="jack" style="left:{jx}px"></i><i class="jack" style="right:{jx}px"></i></div>',
        note='Enclosure only: no title, knobs, LED or footswitch. The title is etched in code (Archivo Expanded ExtraBold 13 px, 0.3 em spacing, #b9bcc3).')
add('footswitch', 98, 98, 40, '<div class="fs" style="left:0;top:0;bottom:auto;margin:0"></div>')

if THEME == 'mix':
    add('knob_pedal', 256, 256, 40,
        '<div class="pedal" style="position:static;width:256px;height:256px;margin:0;background:none;box-shadow:none"><div class="kb" style="--s:256px;cursor:default"><div class="well"></div><div class="metal"><div class="knurl"></div><div class="cap"></div></div></div></div>',
        note='Pedal knob: black fluted skirt, silver cap, no pointer. Draw the ring and the index dot in code (white; dark red on the yellow Drive pedal).')
    add('gold_panel', 480, 300, 24, '<div class="gp" style="width:480px;height:300px"></div>', slice=24,
        note='Brushed gold control panel that sits behind a knob group on the tolex plate. Draw titles and labels on it in near-black.')
    add('wordmark', 190, 44, 18, '<div class="brand" style="margin:0;display:block;white-space:nowrap;width:190px">shred-meOff</div>',
        note='The gold blackletter wordmark for the top bar.')
    add('flames', 1200, 880, 0, '<div style="position:absolute;inset:0;background:url(themes/flames.svg) center bottom/1200px 880px no-repeat"></div>',
        note='The wall of fire, transparent above the flames. Already part of window_bg and plate_bg; supplied for the Record and IR windows.')
    add('win_bg', 1000, 720, 0, '<div class="mock win" style="position:absolute;inset:0;width:1000px;height:720px"></div>', opaque=True,
        note='Background for the Record window (1000 x 720) and the IR library; stretch or crop to the window.')


def layout():
    x = y = rowh = 0
    sheet_w = 2400
    for a in A:
        cw, ch = a['w'] + 2 * a['pad'], a['h'] + 2 * a['pad']
        if x + cw > sheet_w:
            x, y, rowh = 0, y + rowh + 20, 0
        a['sx'], a['sy'], a['cw'], a['ch'] = x, y, cw, ch
        x += cw + 20
        rowh = max(rowh, ch)
    return sheet_w, y + rowh + 20


def build_html():
    sw, sh = layout()
    cells = ''.join(
        f'<div style="position:absolute;left:{a["sx"]}px;top:{a["sy"]}px;width:{a["cw"]}px;height:{a["ch"]}px">'
        f'<div style="position:absolute;left:{a["pad"]}px;top:{a["pad"]}px;width:{a["w"]}px;height:{a["h"]}px">{a["html"]}</div></div>'
        for a in A)
    icons = ''
    html = f'''<!doctype html><html><head><meta charset="utf-8"><link rel="stylesheet" href="foundry.css">{("<link rel=stylesheet href=themes/"+THEME+".css>") if THEME else ""}
<style>html,body{{margin:0;background:transparent!important;width:{sw}px;height:{sh}px;overflow:hidden}}*{{box-sizing:border-box}}
.mock{{background:#07080a}}{'.mock{background:none}' if False else ''}</style></head><body><div style="position:absolute;left:0;top:0;width:{sw}px;height:{sh}px">{cells}</div></body></html>'''
    open(SHEET, 'w', encoding='utf8').write(html)
    return sw, sh


def main():
    if not EDGE:
        sys.exit('Edge not found')
    sw, sh = build_html()
    if os.path.exists(SHOT):
        os.remove(SHOT)
    subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', f'--force-device-scale-factor={SCALE}',
                    f'--window-size={sw},{sh}', '--default-background-color=00000000', '--virtual-time-budget=4000',
                    f'--screenshot={SHOT}', 'file:///' + SHEET.replace('\\', '/')], check=True, capture_output=True)
    img = Image.open(SHOT).convert('RGBA')
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith('.png'):
            os.remove(os.path.join(OUT, f))
    man = {'scale': SCALE, 'designGrid': [1200, 880], 'assets': {}}
    for a in A:
        box = (a['sx'] * SCALE, a['sy'] * SCALE, (a['sx'] + a['cw']) * SCALE, (a['sy'] + a['ch']) * SCALE)
        crop = img.crop(box)
        if a.get('opaque'):
            crop = crop.convert('RGB')
        crop.save(os.path.join(OUT, a['id'] + '.png'), optimize=True)
        e = {'file': a['id'] + '.png', 'w': a['w'], 'h': a['h'], 'pad': a['pad']}
        for k in ('slice', 'note', 'opaque'):
            if k in a:
                e[k] = a[k]
        man['assets'][a['id']] = e
    # icons
    idir = os.path.join(OUT, 'icons')
    os.makedirs(idir, exist_ok=True)
    for k, body in ICONS.items():
        open(os.path.join(idir, k + '.svg'), 'w').write(
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="#ffffff" '
            f'stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round">{body}</svg>')
    json.dump(man, open(os.path.join(OUT, 'art_manifest.json'), 'w'), indent=1)
    os.remove(SHEET) if False else None
    print('wrote', len(A), 'assets and', len(ICONS), 'icons to', OUT)


if __name__ == '__main__':
    main()
