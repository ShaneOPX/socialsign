import re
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
org=(255,140,0); white=(255,255,255); grey=(160,160,160)
def miner(state,rate=None,duty=50,shares=0,best="",msg=""):
    im,d=new(); d.rectangle([0,0,63,14],fill=org); center(d,4,"BTC MINER",(0,0,0))
    if state==2:
        center(d,17,rate,white,2,3); center(d,39,"KH/s @%d%%"%duty,grey)
        center(d,47,"Shares %d"%shares,(0,255,120)); center(d,55,"Best "+best,(255,200,80))
    else:
        y=22; s=msg
        while s:
            cut=len(s)
            if cut>10:
                cut=s.rfind(' ',0,11)
                if cut<=0: cut=10
            center(d,y,s[:cut],(255,90,60) if state==3 else (255,200,80)); s=s[cut:].strip(); y+=10
    d.rectangle([0,0,63,63],outline=org); return im
shots=[(miner(2,"28.4",50,12,"3.2K"),"A. Mining"),(miner(2,"61.0",100,148,"0.045"),"B. 100% duty, small best"),(miner(3,msg="pool refused the login"),"C. Pool problem")]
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
W.save('SocialSign_screens_20261221d.png')
