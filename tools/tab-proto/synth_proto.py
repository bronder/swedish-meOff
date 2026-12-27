"""Synthetic prototype: random guitar licks (known tab) -> Karplus-Strong audio (clean / distorted)
-> Basic Pitch (ONNX) -> note F1, then string/fret assignment by Viterbi with and without a simulated
noisy video prior. Synthetic only: optimistic for audio, the video prior is a simulation, not measured."""
import sys, numpy as np, random, mir_eval
from basic_pitch.inference import predict, Model
from basic_pitch import ICASSP_2022_MODEL_PATH
import os
sr=22050; OPEN=[40,45,50,55,59,64]  # E2 A2 D3 G3 B3 E4
rng=random.Random(1); np.random.seed(1)
def ks(f,dur):
    n=int(sr*dur); N=int(sr/f); b=np.random.uniform(-1,1,N); o=np.zeros(n)
    for i in range(n):
        o[i]=b[i%N]; b[i%N]=0.4985*(b[i%N]+b[(i+1)%N])
    return o
DURS=[.25,.3,.4]
def lick(nn=24):
    notes=[]; t=0.3; pos=5
    for _ in range(nn):
        s=rng.randrange(6); f=max(0,min(15,pos+rng.randint(-3,3))); pos=max(2,f)
        d=rng.choice(DURS); notes.append((t,d,s,f)); t+=d
    return notes,t+0.8
def render(notes,T,dist):
    y=np.zeros(int(sr*T))
    for t,d,s,f in notes:
        m=OPEN[s]+f; x=ks(440*2**((m-69)/12),d+.5)*np.linspace(1,.3,int(sr*(d+.5)))
        i=int(t*sr); y[i:i+len(x)]+=x[:len(y)-i]
    y/=abs(y).max()
    if dist: y=np.tanh(8*y); y=np.convolve(y,np.hanning(8)/np.hanning(8).sum(),'same')
    return (y/abs(y).max()*.8).astype(np.float32)
def cands(m): return [(s,m-OPEN[s]) for s in range(6) if 0<=m-OPEN[s]<=19]
def viterbi(pitches,prior=None):
    C=[cands(p) for p in pitches]; cost=[{c:(0 if not prior else -prior[0](0,c)) for c in C[0]}]; bp=[{}]
    for i in range(1,len(C)):
        cost.append({}); bp.append({})
        for c in C[i]:
            best=min(C[i-1],key=lambda q:cost[i-1][q]+abs(c[1]-q[1])*(1 if min(c[1],q[1])>0 else .2)+abs(c[0]-q[0])*.3)
            tr=abs(c[1]-best[1])*(1 if min(c[1],best[1])>0 else .2)+abs(c[0]-best[0])*.3
            cost[i][c]=cost[i-1][best]+tr-(prior[0](i,c) if prior else 0); bp[i][c]=best
    c=min(cost[-1],key=cost[-1].get); out=[c]
    for i in range(len(C)-1,0,-1): c=bp[i][c]; out.append(c)
    return out[::-1]
def video_prior(truth,fret_sigma,str_acc):
    # simulated: per-note noisy fret estimate + string vote that is right with prob str_acc
    est=[]
    for (_,_,s,f) in truth:
        ef=f+np.random.normal(0,fret_sigma); es=s if np.random.rand()<str_acc else rng.randrange(6); est.append((es,ef))
    return (lambda i,c:2.0*(-abs(c[1]-est[i][1])/1.5)+1.5*(1.0 if c[0]==est[i][0] else 0)),
if __name__=="__main__":
    import soundfile as sf
    for dist in (False,True):
        P=R=F=0; n=0; acc={"audio only":[], "video fret±1.5,str70%":[], "video fret±1,str85%":[]}
        for k in range(6):
            notes,T=lick(); y=render(notes,T,dist); sf.write("tmp.wav",y,sr)
            _,_,ev=predict("tmp.wav",ICASSP_2022_MODEL_PATH)
            ref=np.array([[t,t+d] for t,d,_,_ in notes]); refp=np.array([440*2**((OPEN[s]+f-69)/12) for _,_,s,f in notes])
            est=np.array([[a,b] for a,b,*_ in ev]); estp=np.array([440*2**((p-69)/12) for _,_,p,*_ in ev]) if len(ev) else np.array([])
            if len(est)==0: continue
            p,r,f,_=mir_eval.transcription.precision_recall_f1_overlap(ref,refp,est,estp,onset_tolerance=.05,offset_ratio=None)
            P+=p;R+=r;F+=f;n+=1
            truth=notes; pit=[OPEN[s]+f for _,_,s,f in notes]  # tab step uses ground-truth pitches (isolates the fingering step)
            for name,pr in (("audio only",None),("video fret±1.5,str70%",video_prior(truth,1.5,.7)),("video fret±1,str85%",video_prior(truth,1.0,.85))):
                path=viterbi(pit,pr); acc[name].append(np.mean([ (a==(s,f)) for a,(_,_,s,f) in zip(path,notes)]))
        print("distorted" if dist else "clean", f"note F1 (onset 50ms) P={P/n:.2f} R={R/n:.2f} F1={F/n:.2f}")
        for k,v in acc.items(): print("   string+fret exact:",k, f"{np.mean(v):.2f}")
