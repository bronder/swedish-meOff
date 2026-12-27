# Renders the direction mockups: python render_directions.py [flame|enamel|stack ...]
import subprocess, sys, glob, os
HERE=os.path.dirname(os.path.abspath(__file__))
EDGE=sorted(glob.glob(r'C:\Program Files (x86)\Microsoft\Edge\Application\*\msedge.exe'))[-1]
OUT=os.path.join(HERE,'out'); os.makedirs(OUT,exist_ok=True)
def shot(url,png,w=1200,h=880,scale=1):
    subprocess.run([EDGE,'--headless=new','--disable-gpu','--hide-scrollbars',f'--window-size={w},{h}',f'--force-device-scale-factor={scale}',
        '--virtual-time-budget=4000','--allow-file-access-from-files',f'--screenshot={png}',url],check=True,capture_output=True)
if __name__=='__main__':
    themes=sys.argv[1:] or ['flame','enamel','stack']
    ref='file:///'+os.path.join(HERE,'..','reference.html').replace('\\','/')
    for t in themes:
        for page in ['amp','drive']:
            shot(f'{ref}?theme={t}&clean#{page}',os.path.join(OUT,f'{t}_{page}.png'),scale=1)
            print(t,page)
