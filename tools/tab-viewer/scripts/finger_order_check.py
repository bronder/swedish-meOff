r"""Counts notes where the four fretting fingertips lie in the wrong order along the neck (index should be nearest the nut). Both the prototype's hands.json and a cache written by engine_check (ENGINE_CACHE) are looked at. Paths are the ones used in the 2026-12-27 session; edit SC and the take list."""
import sys,json,numpy as np
sys.path.insert(0,'C:/source/github/swedish-meOff-tab/tools/tab-viewer')
from vt import fusion
from vt.geometry import Calib
SC='C:/Users/scott/AppData/Local/Temp/claude/s/858796634945/scratchpad/hm/'
for t in ['2026-12-26 19-03-26','2026-12-26 21-14-10','2026-12-27 08-49-05','2026-12-27 09-10-55']:
    k=t[-8:]; W=r'C:\Users\scott\AmpSim\TabWork\shred-meOff '+t; L=lambda n:json.load(open(W+'/'+n))
    cal=L('calib.json'); c=Calib(cal['pts'],cal.get('ref_time',0.0),cal.get('fan_fret')); ref=L('hands.json'); reg=L('reg.json'); notes=L('notes.json')
    tok=open(SC+f'cache_B_{k}.txt').read().split(); pos=0; n=int(tok[pos]); pos+=1; cpp=[]
    for i in range(n):
        nh=int(tok[pos]); ok_=int(tok[pos+1]); pos+=2; hs=[]
        for q in range(nh): hs.append([(float(tok[pos+2*j]),float(tok[pos+2*j+1])) for j in range(21)]); pos+=42
        if ok_: pos+=6
        cpp.append(hs)
    fps=60.0
    fr=fusion.Fuser(c,ref,reg,fps,[1920,1080]); fc=fusion.Fuser(c,cpp,reg,fps,[1920,1080])
    def rev(fz,t):
        s=fz.state(t)
        if not s: return None
        f=[x[0] for x in s]; return np.corrcoef([0,1,2,3],f)[0,1]<-0.3 and max(f)-min(f)>0.8
    nr=nc=tot=0
    for nn in notes:
        a=rev(fr,nn['start']); b=rev(fc,nn['start'])
        if a is None or b is None: continue
        tot+=1; nr+=bool(a); nc+=bool(b)
        if a or b: print('   ',round(nn['start'],2),'proto reversed' if a else '','C++ reversed' if b else '')
    print(k,'notes with camera',tot,'| fingers in reversed order: prototype',nr,'C++',nc)
