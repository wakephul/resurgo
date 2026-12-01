# disegna gli sfondi di resurgo (shell/sfondi): tre pieghe grandi, quella in mezzo rossa.
#   python3 shell/sfondi/fai.py shell/sfondi && cd shell/sfondi && for v in chiaro scuro; do
#     rsvg-convert $v.svg | magick - -quality 90 $v.jpg; rm $v.svg; done
import sys
W,H=1920,1200
def piega(i,pts,stops,ang,scuro_ombra):
    x0,y0,a,b,c,d,x1,y1=pts
    bordo=f"M{x0} {y0} C{a} {b} {c} {d} {x1} {y1}"
    p=f"{bordo} L{W+300} {H+300} L-300 {H+300} Z"
    s="".join(f'<stop offset="{o}" stop-color="{col}"/>' for o,col in stops)
    g=f'<linearGradient id="g{i}" gradientTransform="rotate({ang} .5 .5)">{s}</linearGradient>'
    g+=f'<linearGradient id="v{i}" gradientUnits="userSpaceOnUse" x1="0" y1="{min(y0,y1,b,d)}" x2="0" y2="{H+200}"><stop offset="0" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity="0.45"/></linearGradient>'
    ombra=f'<path d="{p}" transform="translate(0 -26)" fill="#000" opacity="{scuro_ombra}" filter="url(#sfoca)"/>'
    corpo=f'<path d="{p}" fill="url(#g{i})"/><path d="{p}" fill="url(#v{i})"/>'
    luce=f'<path d="{bordo}" fill="none" stroke="#fff" stroke-opacity="0.15" stroke-width="10" filter="url(#poco)"/>'
    return g, ombra+corpo+luce
def sfondo(f1,f2,pieghe,ombra=0.5):
    defs=f'<filter id="sfoca" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="45"/></filter><filter id="poco"><feGaussianBlur stdDeviation="6"/></filter><linearGradient id="f" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{f1}"/><stop offset="1" stop-color="{f2}"/></linearGradient>'
    out=f'<rect width="{W}" height="{H}" fill="url(#f)"/>'
    for i,(pts,st,ang) in enumerate(pieghe):
        g,c=piega(i,pts,st,ang,ombra); defs+=g; out+=c
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><defs>{defs}</defs>{out}</svg>'
forme=[(-200,1000, 300,700, 900,-100, 2100,-120),
       (-200,1150, 500,850, 1100,250, 2100,180),
       (-200,1300, 700,1050, 1250,520, 2100,560)]
scuro=sfondo("#1B262C","#0B1013",[
 (forme[0],[(0,"#2E4652"),(1,"#4E6B76")],20),
 (forme[1],[(0,"#8E2414"),(0.5,"#C4311B"),(1,"#F2804A")],20),
 (forme[2],[(0,"#1E2B31"),(1,"#3A4D55")],20)])
chiaro=sfondo("#F6F8F9","#DCE4E7",[
 (forme[0],[(0,"#AFC0C6"),(1,"#DCE5E8")],20),
 (forme[1],[(0,"#B32A16"),(0.5,"#D9432A"),(1,"#F49A62")],20),
 (forme[2],[(0,"#46585E"),(1,"#7D9096")],20)],0.28)
open(sys.argv[1]+"/chiaro.svg","w").write(chiaro); open(sys.argv[1]+"/scuro.svg","w").write(scuro)
