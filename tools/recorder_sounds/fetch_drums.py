import re, sys, os, urllib.request, urllib.parse, json
root = sys.argv[1]
paths = []
for line in open(f'{root}/smd_tree.txt', encoding='utf-8'):
    size, p = line.rstrip('\n').split(' ', 1)
    if p.endswith('.wav'): paths.append(p)
def pick(dir_contains, rrs, fracs):
    out = []
    for rr in rrs:
        files = sorted([p for p in paths if dir_contains in p and f'/RR{rr}/' in p], key=lambda p: int(re.match(r'(\d+)_', p.split('/')[-1]).group(1)))
        for fr in fracs:
            out.append(files[min(len(files) - 1, int(fr * len(files)))])
    return out
sel = {
 'kick':   pick('/Kik_Stereo/', [1, 2], [0.2, 0.5, 0.85]),
 'snare':  pick('/Snare65_Reg_Stereo/', [1, 2], [0.2, 0.5, 0.85]),
 'stick':  pick('/SideStick_Stereo/', [1, 2], [0.4, 0.75]),
 'hatc':   pick('/Hi-Hat Clsd#2 (Samples)/', [1, 2], [0.2, 0.5, 0.85]),
 'hato':   pick('/03 Hat, Open/', [1, 2], [0.4, 0.8]),
 'tom1':   pick('/Toms_Stereo/Tom2', [1], [0.3, 0.6, 0.9]),
 'tom2':   pick('/Toms_Stereo/Tom4', [1], [0.3, 0.6, 0.9]),
 'ride':   pick('/Ride 20 (Samples)/', [1, 2], [0.3, 0.7]),
 'crash':  pick('/Crash 16 (Samples)/', [1, 2], [0.5, 0.8]),
}
base = 'https://raw.githubusercontent.com/sfzinstruments/SMDrums/main/Samples/'
man = {}
for k, lst in sel.items():
    man[k] = []
    for p in lst:
        rel = p[len('Samples/'):]
        dest = f'{root}/smd/{k}_{len(man[k])}.wav'
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        if not os.path.exists(dest):
            with urllib.request.urlopen(base + urllib.parse.quote(rel), timeout=120) as r: open(dest, 'wb').write(r.read())
        man[k].append({'file': dest, 'src': rel})
json.dump(man, open(f'{root}/smd/manifest.json', 'w'), indent=1)
print({k: len(v) for k, v in man.items()})
