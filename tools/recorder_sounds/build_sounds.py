#!/usr/bin/env python3
"""
Builds the recorder's instrument sounds (Source/sounds/*.flac and sounds.json) from the open-licence recordings they come from.
See Source/sounds/README.md for what each source is and its licence. The sources themselves are not kept in this repository:

    python tools/recorder_sounds/build_sounds.py <folder with the downloaded sources> [--eps wurlitzer,cp80,pianet]

The folder holds (as tools/recorder_sounds/fetch_keys.py and fetch_drums.py makes it): Splendid/ (the Steinway), WurlitzerEP200/, CP80/, PianetT/ (each with its
.sfz and Samples/), smd/ (the drum hits and manifest.json).
Each recording is trimmed, faded at its end, stored as 16-bit FLAC, and given a gain that brings every instrument to a common loudness.
"""
import json, math, os, re, sys
import numpy as np
import soundfile as sf

SR = 44100
NOTE = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9, 'A#': 10, 'B': 11}
src = sys.argv[1]
eps = ['wurlitzer']
if '--eps' in sys.argv:
    eps = sys.argv[sys.argv.index('--eps') + 1].split(',')
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.normpath(os.path.join(here, '..', '..', 'Source', 'sounds'))
os.makedirs(out, exist_ok=True)
for f in os.listdir(out):
    if f.endswith('.flac') or f == 'sounds.json':
        os.remove(os.path.join(out, f))


def load(path, offset=0, seconds=None, fade=0.08):
    d, sr = sf.read(path, always_2d=True, dtype='float32')
    d = d[offset:]
    if d.shape[1] == 1:
        d = np.repeat(d, 2, 1)
    d = d[:, :2]
    if sr != SR:
        import scipy.signal as ss
        d = ss.resample_poly(d, SR, sr, axis=0).astype('float32')
    if seconds is not None and len(d) > seconds * SR:
        d = d[: int(seconds * SR)].copy()
        n = int(fade * SR)
        d[-n:] *= np.linspace(1, 0, n)[:, None]
    return d


def rms_db(x):
    return 20 * math.log10(math.sqrt(float((x.astype('float64') ** 2).mean())) + 1e-9)


def write(name, data):
    sf.write(os.path.join(out, name + '.flac'), data, SR, format='FLAC', subtype='PCM_16')


def midi_of(name):
    m = re.match(r'([A-G]#?)(-?\d+)', name)
    return NOTE[m.group(1)] + 12 * (int(m.group(2)) + 1)


def parse_sfz(path):
    groups, cur = [], None
    for line in open(path, encoding='utf-8', errors='ignore'):
        line = line.split('//')[0].strip()
        if line.startswith('<group>'):
            cur = {'regions': [], 'label': ''}
            groups.append(cur)
            continue
        if cur is None:
            continue
        m = re.match(r'group_label=(\S+)', line)
        if m:
            cur['label'] = m.group(1)
        if line.startswith('<region>'):
            cur['regions'].append(dict(re.findall(r'(\w+)=(\S+)', line)))
    return groups


manifest = {'rate': SR, 'sets': {}}


def add_pitched(key, zones, layers, release, target_db=-24.0):
    """zones: list of dicts with data, root, lo, hi, tune, layer, volume(dB). Normalises on the middle layer."""
    mid = [z for z in zones if z['layer'] == layers // 2] or zones
    level = np.mean([rms_db(z['data'][: int(1.5 * SR)]) + z.get('volume', 0.0) for z in mid])
    norm = target_db - level
    entry = {'layers': layers, 'roundRobins': 1, 'release': release, 'zones': []}
    for i, z in enumerate(zones):
        name = f'{key}_{i:02d}'
        write(name, z['data'])
        entry['zones'].append({'file': name, 'layer': z['layer'], 'rr': 0, 'root': z['root'], 'lo': z['lo'], 'hi': z['hi'],
                               'tune': z.get('tune', 0.0), 'gainDb': round(norm + z.get('volume', 0.0), 2)})
    manifest['sets'][key] = entry


def spans(roots):
    """key ranges that split halfway between neighbouring roots"""
    roots = sorted(set(roots))
    r = {}
    for i, x in enumerate(roots):
        lo = 0 if i == 0 else (roots[i - 1] + x) // 2 + 1
        hi = 127 if i == len(roots) - 1 else (x + roots[i + 1]) // 2
        r[x] = (lo, hi)
    return r


# ---- the Steinway (public domain), one layer: the mezzo-piano samples
zs = []
for f in sorted(os.listdir(f'{src}/Splendid')):
    zs.append({'data': load(f'{src}/Splendid/{f}', seconds=9.0, fade=0.3), 'root': midi_of(f[3:-5]), 'layer': 0})
sp = spans([z['root'] for z in zs])
for z in zs:
    z['lo'], z['hi'] = sp[z['root']]
add_pitched('piano', zs, 1, 0.35, -21.0)


# ---- electric pianos (Greg Sullivan, CC BY 3.0): two layers from the SFZ regions
def sfz_set(key, folder, sfz, labels, release, seconds=None, target_db=-25.0):
    groups = [g for g in parse_sfz(f'{src}/{folder}/{sfz}.sfz') if g['label'] in labels]
    zones = []
    for layer, label in enumerate(labels):
        g = [g for g in groups if g['label'] == label][0]
        for r in g['regions']:
            f = r['sample'].replace('$EXT', 'flac')
            zones.append({'data': load(f'{src}/{folder}/Samples/{f}', int(r.get('offset', 0)), seconds, 0.2), 'root': int(r['pitch_keycenter']),
                          'lo': int(r['lokey']), 'hi': int(r['hikey']), 'tune': float(r.get('tune', 0)), 'volume': float(r.get('volume', 0)), 'layer': layer})
    add_pitched(key, zones, len(labels), release, target_db)


if 'wurlitzer' in eps:
    sfz_set('wurlitzer', 'WurlitzerEP200', 'WurlitzerEP200', ['mp', 'f'], 0.25, 6.0)
if 'cp80' in eps:
    sfz_set('cp80', 'CP80', 'CP80', ['MP', 'F'], 0.3, 6.0)
if 'pianet' in eps:
    sfz_set('pianet', 'PianetT', 'PianetT', ['P', 'FF'], 0.15, 6.0)

# ---- the drums (SM Drums, public domain)
man = json.load(open(f'{src}/smd/manifest.json'))
trim = {'kick': 1.3, 'snare': 0.9, 'stick': 0.8, 'hatc': 0.6, 'hato': 2.2, 'tom1': 2.0, 'tom2': 2.2, 'ride': 3.5, 'crash': 6.0}
layers_of = {'kick': 3, 'snare': 3, 'stick': 2, 'hatc': 3, 'hato': 2, 'tom1': 3, 'tom2': 3, 'ride': 2, 'crash': 2}
loaded = {}
for k, lst in man.items():
    if k not in layers_of or k == 'stick':      # the cross-stick is fetched but not used (yet)
        continue
    L = layers_of[k]
    rrs = len(lst) // L
    loaded[k] = []
    for i, m in enumerate(lst):
        rr, layer = divmod(i, L)
        loaded[k].append((layer, rr, load(os.path.join(src, 'smd', os.path.basename(m['file'])), seconds=trim[k], fade=0.25 if trim[k] > 1.0 else 0.05)))
    manifest['sets'][k] = {'layers': L, 'roundRobins': rrs, 'release': 0.0, 'zones': []}
# one factor for the whole kit keeps its natural balance: the middle snare layer peaks at -7 dBFS
ref = max(float(np.abs(d).max()) for (layer, rr, d) in loaded['snare'] if layer == 1)
norm_db = -7.0 - 20 * math.log10(ref)
for k, lst in loaded.items():
    for i, (layer, rr, d) in enumerate(lst):
        name = f'drum_{k}_{i:02d}'
        write(name, d)
        manifest['sets'][k]['zones'].append({'file': name, 'layer': layer, 'rr': rr, 'root': 60, 'lo': 0, 'hi': 127, 'tune': 0.0, 'gainDb': round(norm_db, 2)})

json.dump(manifest, open(os.path.join(out, 'sounds.json'), 'w'), indent=1)
total = sum(os.path.getsize(os.path.join(out, f)) for f in os.listdir(out))
print('sets:', ', '.join(manifest['sets']), '| files:', len(os.listdir(out)), '| %.1f MB' % (total / 1e6))
