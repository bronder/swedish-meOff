# Generates flames.svg: layered flame tongues (original artwork) for the "Hellfire" direction.
import random, math
random.seed(11)
W,H=1200,880
def tongue(cx,base,h,w,lean):
    # teardrop-ish flame: wide at base, S-curved tip
    tx=cx+lean; ty=base-h
    return (f"M{cx-w:.0f} {base} C{cx-w*1.05:.0f} {base-h*.35:.0f} {cx-w*.25+lean*.3:.0f} {base-h*.55:.0f} {tx:.0f} {ty:.0f} "
            f"C{cx+w*.15+lean*.5:.0f} {base-h*.5:.0f} {cx+w*1.1:.0f} {base-h*.3:.0f} {cx+w:.0f} {base} Z")
def layer(n,hmin,hmax,wmin,wmax,fill,seedoff=0):
    out=[]
    for i in range(n):
        cx=(i+random.random()*.8)*W/n-30
        h=random.uniform(hmin,hmax)*(1-.35*math.exp(-((cx-W/2)/380)**2)*0)  # keep tall everywhere
        w=random.uniform(wmin,wmax); lean=random.uniform(-70,70)
        out.append(f'<path d="{tongue(cx,H+30,h,w,lean)}" fill="{fill}"/>')
    return "\n".join(out)
svg=f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">
<defs>
<linearGradient id="g1" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#ffb23a"/><stop offset=".45" stop-color="#e2420a"/><stop offset="1" stop-color="#5a0a02"/></linearGradient>
<linearGradient id="g2" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fff1a8"/><stop offset=".4" stop-color="#ff9a1f"/><stop offset="1" stop-color="#c4300a"/></linearGradient>
<linearGradient id="g3" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#fffbe0"/><stop offset=".5" stop-color="#ffd24a"/><stop offset="1" stop-color="#ff8a1a"/></linearGradient>
<filter id="f" x="-10%" y="-10%" width="120%" height="120%"><feTurbulence type="fractalNoise" baseFrequency=".0035 .012" numOctaves="2" seed="4" result="n"/><feDisplacementMap in="SourceGraphic" in2="n" scale="110" xChannelSelector="R" yChannelSelector="G"/><feGaussianBlur stdDeviation="1.6"/></filter>
<filter id="f2" x="-10%" y="-10%" width="120%" height="120%"><feTurbulence type="fractalNoise" baseFrequency=".005 .016" numOctaves="2" seed="9" result="n"/><feDisplacementMap in="SourceGraphic" in2="n" scale="80" xChannelSelector="R" yChannelSelector="G"/><feGaussianBlur stdDeviation="1.2"/></filter>
</defs>
<g filter="url(#f)" opacity=".95">{layer(9,360,620,70,120,'url(#g1)')}</g>
<g filter="url(#f2)">{layer(12,240,430,50,90,'url(#g2)')}</g>
<g filter="url(#f2)">{layer(14,120,250,36,64,'url(#g3)')}</g>
</svg>'''
open('flames.svg','w').write(svg)
