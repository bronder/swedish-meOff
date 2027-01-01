import re, sys, os, urllib.request, urllib.parse
root = sys.argv[1]
def get(url, dest):
    if os.path.exists(dest) and os.path.getsize(dest) > 0: return
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    with urllib.request.urlopen(url, timeout=60) as r: data = r.read()
    open(dest, 'wb').write(data)
def parse(path):
    groups, cur = {}, None
    for line in open(path, encoding='utf-8', errors='ignore'):
        line = line.split('//')[0].strip()
        if line.startswith('<group>'): cur = {'regions': []}; groups[len(groups)] = cur; continue
        if cur is None: continue
        m = re.match(r'group_label=(\S+)', line)
        if m: cur['label'] = m.group(1)
        if line.startswith('<region>'):
            kv = dict(re.findall(r'(\w+)=([^\s]+(?: [^\s=]+)*?)(?=\s+\w+=|$)', line))
            cur['regions'].append(kv)
    return groups
base = 'https://raw.githubusercontent.com/sfzinstruments/GregSullivan.E-Pianos/master/'
jobs = [('Wurlitzer EP200', 'WurlitzerEP200', {'mp', 'f'}), ('CP80', 'CP80', {'MP', 'F'}), ('Pianet T', 'PianetT', {'P', 'FF'})]
for d, n, want in jobs:
    g = parse(f'{root}/{n}/{n}.sfz')
    for grp in g.values():
        if grp.get('label') in want:
            for r in grp['regions']:
                f = r['sample'].replace('$EXT', 'flac')
                get(base + urllib.parse.quote(d) + '/Samples/' + urllib.parse.quote(f), f'{root}/{n}/Samples/{f}')
    print(n, 'ok')
# Steinway (public domain) - the mezzo-piano layer, every third note or so
notes = ['C2','E2','G2','A#2','C3','E3','G3','B3','D4','F4','A4','C#5','E5','G5','C6','F1','C#1']
pb = 'https://raw.githubusercontent.com/sfzinstruments/SplendidGrandPiano/master/Samples/'
for nn in notes:
    f = f'Mp {nn}.flac'
    get(pb + urllib.parse.quote(f), f'{root}/Splendid/{f}')
print('piano ok')
