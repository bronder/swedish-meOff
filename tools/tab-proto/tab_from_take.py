"""Run on one take's WAV (ideally the clean guitar file). Local only; writes next to the given --out, never uploads.
  python tab_from_take.py clean.wav --out notes.json
Standard tuning, single notes. Output: notes (time, pitch, string/fret by audio-only Viterbi) + an ASCII tab."""
import argparse, json, numpy as np
from basic_pitch.inference import predict
from basic_pitch import ICASSP_2022_MODEL_PATH as M
import synth_proto as S
from sweep import clean
ap=argparse.ArgumentParser(); ap.add_argument("wav"); ap.add_argument("--out",default="notes.json")
ap.add_argument("--onset",type=float,default=.7); ap.add_argument("--frame",type=float,default=.4); ap.add_argument("--minlen",type=float,default=60)
a=ap.parse_args()
import soundfile as sf, tempfile, os
x,sr=sf.read(a.wav,always_2d=True); x=x.mean(1)          # clean file is mono, 24-bit, low level: normalise to -3 dBFS peak
x=x/max(abs(x).max(),1e-9)*.7; tmp=os.path.join(tempfile.gettempdir(),"tab_in.wav"); sf.write(tmp,x,sr,subtype="PCM_24"); src=a.wav; a.wav=tmp
_,_,ev=predict(a.wav,M,onset_threshold=a.onset,frame_threshold=a.frame,minimum_note_length=a.minlen,minimum_frequency=75,maximum_frequency=1400)
ev=clean([(s,e,p,amp) for s,e,p,amp,_ in ev],True)
path=S.viterbi([int(e[2]) for e in ev]) if ev else []
notes=[dict(start=round(e[0],3),end=round(e[1],3),midi=int(e[2]),string=p[0],fret=p[1]) for e,p in zip(ev,path)]
json.dump(notes,open(a.out,"w"),indent=1)
names="eBGDAE"; rows={s:"" for s in range(6)}
cols=[]
for n in notes: cols.append({s:(str(n["fret"]) if s==n["string"] else "") for s in range(6)})
for s in (5,4,3,2,1,0):
    print(names[5-s]+"|"+"".join(c[s].ljust(3,"-") for c in cols)+"|")
print(len(notes),"notes ->",a.out); os.remove(tmp)
