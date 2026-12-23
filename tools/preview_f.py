import re, math
from PIL import Image, ImageDraw, ImageFont
GFX='/root/Arduino/libraries/Adafruit_GFX_Library/src/'
src=open(GFX+'glcdfont.c').read()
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
def tw(s,sx=1): return len(s)*6*sx-sx
def center(d,y,s,c,sx=1,sy=1): text(d,max(0,(64-tw(s,sx))//2),y,s,c,sx,sy)
def gfxfont(name):
    t=open(GFX+'Fonts/'+name+'.h').read()
    bm=[int(x,16) for x in re.findall(r'0x([0-9A-Fa-f]{2})',t[t.index('Bitmaps[]'):t.index('};',t.index('Bitmaps[]'))])]
    gs=t[t.index('Glyphs[]'):]; gs=gs[:gs.index('};')]
    g=[tuple(map(int,m)) for m in re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}',gs)]
    fl=re.search(r'0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(\d+)\s*\}',t[t.index('GFXfont'):])
    return (bm,g,int(fl.group(1),16),int(fl.group(3))) if fl else (bm,g,0x20,6)
def gfx_draw(font,s,x,y,put):          # put(px,py,v)
    bm,g,first,yadv=font; cx=x
    for ch in s:
        off,w,h,xadv,xo,yo=g[ord(ch)-first]; bit=0
        for yy in range(h):
            for xx in range(w):
                if not(bit&7): b=bm[off+(bit>>3)]
                v=b&0x80; b<<=1; bit+=1
                if v: put(cx+xo+xx,y+yo+yy,255)
        cx+=xadv
    return cx-x
def bounds(font,s,x,y):
    bm,g,first,yadv=font; pts=[]; cx=x
    for ch in s:
        off,w,h,xadv,xo,yo=g[ord(ch)-first]
        pts+= [(cx+xo,y+yo),(cx+xo+w-1,y+yo+h-1)]; cx+=xadv
    x1=min(p[0] for p in pts); x2=max(p[0] for p in pts); y1=min(p[1] for p in pts); y2=max(p[1] for p in pts)
    return x1,y1,x2-x1+1,y2-y1+1
SERIF=gfxfont('FreeSerifBoldItalic12pt7b'); TOM=gfxfont('TomThumb')
def script(d,w,top,dstW):
    cv={}
    def put(px,py,v): cv[(px,py)]=v
    bx,by,bw,bh=bounds(SERIF,w,0,28)
    gfx_draw(SERIF,w,2-bx,28,put)
    k=dstW/bw; dh=round(bh*k)
    for dy in range(dh):
        for dx in range(dstW):
            sx0=2+dx/k; sx1=2+(dx+1)/k; sy0=by+dy/k; sy1=by+(dy+1)/k; sm=ar=0
            for yy in range(math.floor(sy0),math.ceil(sy1)):
                for xx in range(math.floor(sx0),math.ceil(sx1)):
                    if xx<0 or yy<0 or xx>=100 or yy>=36: continue
                    a=(min(sx1,xx+1)-max(sx0,xx))*(min(sy1,yy+1)-max(sy0,yy)); sm+=a*cv.get((xx,yy),0); ar+=a
            if ar<=0: continue
            cov=sm/ar/255
            if cov<.12: continue
            t=dx/dstW
            d.point(((64-dstW)//2+dx,top+dy),fill=(int(255*t*cov),int((220-150*t)*cov),int((210-110*t)*cov)))
    return dh
def tiny(d,base,s,col):
    bx,by,bw,bh=bounds(TOM,s,0,base)
    x0=max(0,(64-bw)//2-bx)
    gfx_draw(TOM,s,x0,base,lambda px,py,v: d.point((px,py),fill=col) if 0<=px<64 and 0<=py<64 else None)
def splash():
    im,d=new(); dh=script(d,"Social",3,60); text(d,(64-46)//2,26,"SIGN",(255,255,255),2,2)
    f=(75,75,75); tiny(d,48,"192.168.1.52",f); tiny(d,55,"firmware 20261223a",f); tiny(d,62,"signhq.app",f); return im,dh
def commas(n):
    v=str(n); i=len(v)-3
    while i>0: v=v[:i]+","+v[i:]; i-=3
    return v
def shortnum(n):
    if n<10000: return str(n)
    if n<1000000: return ("%.1f"%(n/1000) if n<100000 else "%.0f"%(n/1000))+"K"
    return "%.1fM"%(n/1e6)
cfg=dict(time=(255,255,255),date=(0,170,170),temp=(255,200,80),hi=(255,90,60),lo=(80,150,255),fol=(220,220,220))
def person(d,x,y,c): d.ellipse([x+1,y,x+3,y+2],fill=c); d.rectangle([x,y+4,x+4,y+6],fill=c)
def digital(h24=False,ap=True,mine=False,hour=7,minute=45):
    im,d=new(); hh=hour if h24 else ((hour%12) or 12)
    buf=("%02d:%02d" if h24 else "%d:%02d")%(hh,minute); w=len(buf)*12-2; a=(not h24) and ap
    x0=max(0,(64-(w+(6 if a else 0)))//2); text(d,x0,1,buf,cfg['time'],2,3)
    if a: text(d,x0+w+1,3,"A" if hour<12 else "P",cfg['date']); text(d,x0+w+1,13,"M",cfg['date'])
    center(d,27,"Wed Dec 23",cfg['date']); d.line([4,36,59,36],fill=(40,40,60))
    d.ellipse([2,40,14,52],fill=(255,190,0)); text(d,22,38,"72",cfg['temp'],1,2); d.ellipse([34,38,36,40],outline=cfg['temp']); text(d,45,38,"78",cfg['hi']); text(d,45,46,"61",cfg['lo'])
    if mine: center(d,55,"BTC 12.3K",(255,140,0))
    else:
        f=commas(12345) if 12345<100000 else shortnum(12345); x=(64-(8+len(f)*6-1))//2; person(d,x,55,(255,0,80)); text(d,x+8,55,f,cfg['fol'])
    return im
def polar(r,deg):
    a=math.radians(deg); return int(round(31.5+r*math.sin(a))),int(round(31.5-r*math.cos(a)))
def hand(d,deg,r0,r1,c,thick):
    x0,y0=polar(r0,deg); x1,y1=polar(r1,deg); d.line([x0,y0,x1,y1],fill=c)
    if thick:
        if abs(x1-x0)>abs(y1-y0): d.line([x0,y0+1,x1,y1+1],fill=c)
        else: d.line([x0+1,y0,x1+1,y1],fill=c)
def analog(page,hour=10,minute=9,sec=37):
    im,d=new(); tc=cfg['time']; dc=cfg['date']
    for i in range(12):
        major=i%3==0; x0,y0=polar(26 if major else 28,i*30); x1,y1=polar(31,i*30); d.line([x0,y0,x1,y1],fill=tc if major else dc)
        if major:
            if i%6==0: d.line([x0+1,y0,x1+1,y1],fill=tc)
            else: d.line([x0,y0+1,x1,y1+1],fill=tc)
    m=minute+sec/60; hand(d,((hour%12)+m/60)*30,18,23,tc,True); hand(d,m*6,18,27,tc,False); hand(d,sec*6,18,27,(255,60,60),False)
    if page==0: center(d,16,"WED",dc); center(d,24,"23",tc,2,2); center(d,39,"DEC",dc)
    elif page==1:
        center(d,19,"72",cfg['temp'],2,2); hi,lo="78","61"; w=(len(hi)+1+len(lo))*6-1; x=(64-w)//2
        text(d,x,36,hi,cfg['hi']); text(d,x+len(hi)*6,36,"/",(120,120,120)); text(d,x+(len(hi)+1)*6,36,lo,cfg['lo'])
    elif page==2: person(d,30,19,(255,0,80)); center(d,29,shortnum(12345),cfg['fol']); center(d,38,"fans",(120,120,120))
    else: center(d,19,"BTC",(255,140,0)); center(d,28,"12.3K",(255,255,255)); center(d,37,"H/s",(120,120,120))
    return im
def volume(v):
    im,d=new(); t=(0,190,190); d.rectangle([0,0,63,11],fill=t); d.rectangle([4,4,5,7],fill=0); d.polygon([(6,4),(6,7),(10,10),(10,1)],fill=0)
    center(d,2,"VOLUME",(0,0,0)); center(d,18,str(v),(255,255,255),2,3); d.rectangle([5,46,58,53],outline=(255,255,255)); d.rectangle([6,47,6+(52*v)//100-1,52],fill=(0,220,80)); d.rectangle([0,0,63,63],outline=t); return im
S=8
def led(im):
    o=Image.new('RGB',(64*S,64*S),(8,8,10)); od=ImageDraw.Draw(o)
    for y in range(64):
        for x in range(64):
            p=im.getpixel((x,y)); od.ellipse([x*S+1,y*S+1,x*S+S-2,y*S+S-2],fill=p if sum(p) else (24,24,28))
    return o
sp,dh=splash()
shots=[(splash()[0],"A. Splash"),(digital(),"B. Digital, AM/PM"),(digital(mine=True,hour=15),"C. Digital, mining row"),(volume(40),"D. Volume"),
       (analog(0),"E. Analog: date"),(analog(1),"F. Analog: weather"),(analog(2,hour=2,minute=50,sec=10),"G. Analog: followers"),(analog(3,hour=6,minute=30,sec=50),"H. Analog: mining")]
cols=4; rows=2
W=Image.new('RGB',(cols*(64*S+20)+20,rows*(64*S+60)+20),(255,255,255)); w=ImageDraw.Draw(W); f=ImageFont.load_default(size=22)
for i,(im,l) in enumerate(shots):
    x=20+(i%cols)*(64*S+20); y=20+(i//cols)*(64*S+60); W.paste(led(im),(x,y+36)); w.text((x,y),l,fill=(0,0,0),font=f)
W.save('/home/claude/audio/SocialSign_screens_20261223a.png'); print("splash script height",dh)
