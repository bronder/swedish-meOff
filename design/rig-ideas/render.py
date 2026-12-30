"""Render the rig-idea views to PNG with headless Edge:  python render.py [view ...]  -> out/<view>.png (2x)."""
import subprocess, sys, os, pathlib
here = pathlib.Path(__file__).parent.resolve()
edge = next(p for p in [r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Microsoft\Edge\Application\msedge.exe'] if os.path.exists(p))
views = sys.argv[1:] or ['A-main','B-main','C-main','A-cab','A-cab-bypassed','A-pre-picker','A-post-picker','A-nam','A-legacy']
(here/'out').mkdir(exist_ok=True)
for v in views:
    out = here/'out'/f'{v}.png'
    subprocess.run([edge,'--headless=new','--disable-gpu','--hide-scrollbars','--force-device-scale-factor=2','--window-size=1200,880',
        '--virtual-time-budget=4000',f'--screenshot={out}',f'file:///{(here/"rig.html").as_posix()}?v={v}'],check=True,capture_output=True)
    print('wrote',out)
