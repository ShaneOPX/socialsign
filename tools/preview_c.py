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
a,d=new()
center(d,1,"10:42",(255,255,255),2,3); center(d,27,"Mon Dec 21",(0,170,170))
d.line([4,36,59,36],fill=(40,40,60))
for k in(-1,0,1):
    for j in(-1,0,1):
        if k or j: d.line([9+k*6,45+j*6,9+k*7,45+j*7],fill=(255,190,0))
d.ellipse([5,41,13,49],fill=(255,190,0))
text(d,22,38,"34",(255,200,80),1,2); d.ellipse([34,38,36,40],outline=(255,200,80))
text(d,45,38,"41",(255,90,60)); text(d,45,46,"27",(80,150,255))
def person(d,x,y,c): d.ellipse([x+1,y,x+3,y+2],fill=c); d.rectangle([x,y+4,x+4,y+6],fill=c)
f="1,204"; x=(64-(8+len(f)*6-1))//2; person(d,x,55,(255,0,80)); text(d,x+8,55,f,(220,220,220))
b,d=new(); pk=(255,0,80)
d.rectangle([0,0,63,14],fill=pk); center(d,4,"TikTok",(255,255,255)); center(d,21,"1204",(255,255,255),2,3); center(d,46,"followers",(160,160,160)); center(d,55,"+3 new",(0,255,120)); d.rectangle([0,0,63,63],outline=pk)
S=8
def led(im):
    o=Image.new('RGB',(64*S,64*S),(8,8,10)); od=ImageDraw.Draw(o)
    for y in range(64):
        for x in range(64):
            p=im.getpixel((x,y)); od.ellipse([x*S+1,y*S+1,x*S+S-2,y*S+S-2],fill=p if sum(p) else (24,24,28))
    return o
W=Image.new('RGB',(64*S*2+60,64*S+80),(255,255,255)); w=ImageDraw.Draw(W)
f=ImageFont.load_default(size=22)
for i,(im,l) in enumerate([(a,"A. Clock screen"),(b,"B. Follower screen")]):
    x=20+i*(64*S+20); W.paste(led(im),(x,45)); w.text((x,12),l,fill=(0,0,0),font=f)
w.text((20,64*S+52),"Sample data. Top of each panel = up.",fill=(0,0,0),font=f)
W.save('SocialSign_screens_20261221c.png')
