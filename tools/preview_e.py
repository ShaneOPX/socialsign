import re, math
from PIL import Image, ImageDraw, ImageFont
src=open('/root/Arduino/libraries/Adafruit_GFX_Library/src/glcdfont.c').read()
F=[int(x,16) for x in re.findall(r'0x[0-9A-Fa-f]{2}',src[src.index('{'):])]
def new():
    im=Image.new('RGB',(64,64)); return im,ImageDraw.Draw(im)
def text(d,x,y,s,c,sx=1,sy=1):
    for ch in s:
        for i in range(5):
            b=F[ord(ch)*5+i]
            for j in range(8):
                if b>>j&1: d.rectangle([x+i*sx,y+j*sy,x+i*sx+sx-1,y+j*sy+sy-1],fill=c)
        x+=6*sx
def center(d,y,s,c,sx=1,sy=1): text(d,max(0,(64-(len(s)*6*sx-sx))//2),y,s,c,sx,sy)
teal=(0,190,190)
def sound(bars,mics=True):
    im,d=new(); d.rectangle([0,0,63,11],fill=teal); center(d,2,"SOUND",(0,0,0))
    for b,v in enumerate(bars):
        h=min(48,int(v*48+0.5)); x=2+b*4
        for y in range(h):
            f=y/48; col=(0,220,80) if f<0.55 else ((240,210,0) if f<0.8 else (255,50,30))
            d.line([x,62-y,x+2,62-y],fill=col)
    if not mics: center(d,30,"mics off",(200,200,200))
    d.rectangle([0,0,63,63],outline=teal); return im
def startup():
    im,d=new(); center(d,2,"SocialSign",(0,210,255)); center(d,15,"Wi-Fi",(160,160,160)); center(d,25,"HomeNet",(255,255,255))
    ip="10.0.0.52"; w=sum(4 if c=='.' else 6 for c in ip); x=max(0,(64-w+1)//2)
    for c in ip:
        text(d,x-1 if c=='.' else x,39,c,(0,255,120)); x+=4 if c=='.' else 6
    center(d,55,"v21e S3",(110,110,110)); return im
talk=[.55,.78,.9,.82,.7,.6,.5,.45,.32,.28,.2,.15,.1,.06,.04]
clap=[.3,.42,.55,.62,.7,.78,.85,.9,.92,.95,.9,.85,.8,.72,.6]
quiet=[.12,.1,.06,.04,.03,.02,.02,.01,.01,0,0,0,0,0,0]
shots=[(sound(talk),"A. Someone talking"),(sound(clap),"B. Double clap (loud, wide)"),(startup(),"C. Start-up screen, S3 board")]
S=8
def led(im):
    o=Image.new('RGB',(64*S,64*S),(8,8,10)); od=ImageDraw.Draw(o)
    for y in range(64):
        for x in range(64):
            p=im.getpixel((x,y)); od.ellipse([x*S+1,y*S+1,x*S+S-2,y*S+S-2],fill=p if sum(p) else (24,24,28))
    return o
W=Image.new('RGB',(64*S*3+80,64*S+80),(255,255,255)); w=ImageDraw.Draw(W); f=ImageFont.load_default(size=22)
for i,(im,l) in enumerate(shots):
    x=20+i*(64*S+20); W.paste(led(im),(x,45)); w.text((x,12),l,fill=(0,0,0),font=f)
w.text((20,64*S+52),"Sample data. Top of each panel = up.",fill=(0,0,0),font=f)
W.save('/home/claude/audio/SocialSign_screens_20261221e.png')
