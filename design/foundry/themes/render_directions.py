# Renders the direction mockups: python render_directions.py [flame|enamel|stack ...]
import subprocess, sys, glob, os
HERE=os.path.dirname(os.path.abspath(__file__))
EDGE=sorted(glob.glob(r'C:\Program Files (x86)\Microsoft\Edge\Application\*\msedge.exe'))[-1]
OUT=os.path.join(HERE,'out'); os.makedirs(OUT,exist_ok=True)
def shot(url,png,w=1200,h=880,scale=1):
    subprocess.run([EDGE,'--headless=new','--disable-gpu','--hide-scrollbars',f'--window-size={w},{h}',f'--force-device-scale-factor={scale}',
        '--virtual-time-budget=4000','--allow-file-access-from-files',f'--screenshot={png}',url],check=True,capture_output=True)
if __name__=='__main__':
    themes=[a for a in sys.argv[1:] if a in('flame','enamel','stack','mix')] or ['flame','enamel','stack']
    pages=[a for a in sys.argv[1:] if a not in('flame','enamel','stack','mix')] or ['amp','drive']
    ref='file:///'+os.path.join(HERE,'..','reference.html').replace('\\','/')
    for t in themes:
        for page in pages:
            sz=(1000,720) if page=='record' else (640,520) if page=='irlib' else (1200,880)
            shot(f'{ref}?theme={t}&clean#{page}',os.path.join(OUT,f'{t}_{page}.png'),w=sz[0],h=sz[1],scale=1)
            print(t,page)
