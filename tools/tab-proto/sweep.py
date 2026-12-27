"""Sweep Basic Pitch settings + single-note cleanup on synthetic licks; prints precision/recall/F1."""
import numpy as np, itertools, soundfile as sf, mir_eval
from basic_pitch.inference import predict
from basic_pitch import ICASSP_2022_MODEL_PATH as M
import synth_proto as S
def clean(ev, mono):
    ev=sorted([e for e in ev if 40<=e[2]<=88],key=lambda e:e[0])
    if not mono: return ev
    # Monophonic: within a 70 ms onset cluster keep only the strongest; a ghost that starts inside a stronger sounding
    # note at an octave/12+7 harmonic interval is dropped; otherwise overlaps are resolved by ending the earlier note.
    keep=[]
    for e in sorted(ev,key=lambda e:-e[3]):
        if any(abs(e[0]-k[0])<0.07 for k in keep): continue
        if any(k[0]<e[0]<k[1] and (e[2]-k[2]) in (12,19,24) and e[3]<k[3] for k in keep): continue
        keep.append(e)
    keep.sort(); out=[]
    for i,e in enumerate(keep):
        end=min(e[1],keep[i+1][0]) if i+1<len(keep) else e[1]
        out.append((e[0],end,e[2],e[3]))
    return out
def run(dist,on,fr,ml,mono,n=6):
    S.rng.seed(1); np.random.seed(1); P=R=F=0
    for k in range(n):
        notes,T=S.lick(); y=S.render(notes,T,dist); sf.write("tmp.wav",y,S.sr)
        _,_,ev=predict("tmp.wav",M,onset_threshold=on,frame_threshold=fr,minimum_note_length=ml,minimum_frequency=75,maximum_frequency=1400)
        ev=[(a,b,p,amp) for a,b,p,amp,_ in ev]; ev=clean(ev,mono)
        ref=np.array([[t,t+d] for t,d,_,_ in notes]); rp=np.array([440*2**((S.OPEN[s]+f-69)/12) for _,_,s,f in notes])
        if not ev: continue
        est=np.array([[a,b] for a,b,*_ in ev]); ep=np.array([440*2**((e[2]-69)/12) for e in ev])
        p,r,f,_=mir_eval.transcription.precision_recall_f1_overlap(ref,rp,est,ep,onset_tolerance=.05,offset_ratio=None)
        P+=p;R+=r;F+=f
    return P/n,R/n,F/n
if __name__=="__main__":
    import sys
    if len(sys.argv)>1: S.DURS=[float(x) for x in sys.argv[1].split(",")]; print("note lengths (s):",S.DURS)
    for dist in (False,True):
        print("distorted" if dist else "clean")
        for on,fr,ml,mono in [(.5,.3,127.7,False),(.5,.3,127.7,True),(.6,.3,100,True),(.7,.4,100,True),(.8,.4,100,True),(.6,.4,150,True),(.7,.4,60,True),(.7,.4,40,True)]:
            p,r,f=run(dist,on,fr,ml,mono); print(f"  onset={on} frame={fr} minlen={ml}ms mono={mono}: P={p:.2f} R={r:.2f} F1={f:.2f}")
