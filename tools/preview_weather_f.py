exec(open('preview_f_base.py').read())
SUN=(255,190,0); CLOUD=(150,160,175); RAIN=(30,120,255); WHITE=(230,240,255); BLUE=(60,150,255)
def circ(d,cx,cy,r,c): d.ellipse([cx-r,cy-r,cx+r,cy+r],fill=c)
def icon(d,x,y,code):
    def cl(cx,cy): circ(d,cx+4,cy+5,3,CLOUD); circ(d,cx+9,cy+4,4,CLOUD); d.rectangle([cx+3,cy+5,cx+12,cy+8],fill=CLOUD)
    if code<=1:
        circ(d,x+7,y+7,4,SUN)
        for k in (-1,0,1):
            for j in (-1,0,1):
                if k or j: d.line([x+7+k*6,y+7+j*6,x+7+k*7,y+7+j*7],fill=SUN)
    elif code==2: circ(d,x+4,y+4,4,SUN); cl(x+1,y+4)
    elif code==3: cl(x+1,y+3)
    elif code in(45,48):
        cl(x+1,y+1)
        for k in range(2): d.line([x+2+k*2,y+11+k*3,x+11+k*2,y+11+k*3],fill=(120,130,145))
    elif 51<=code<=57:
        cl(x+1,y)
        for k in range(3): d.point((x+4+k*3,y+12+(k&1)*2),fill=(120,180,255))
    elif 71<=code<=77 or code in(85,86):
        cl(x+1,y)
        for k in range(3): d.point((x+4+k*4,y+12+(k&1)),fill=WHITE)
    elif code>=95:
        cl(x+1,y); d.line([x+9,y+9,x+6,y+12],fill=SUN); d.line([x+6,y+12,x+9,y+12],fill=SUN); d.line([x+9,y+12,x+6,y+15],fill=SUN)
    else:
        cl(x+1,y)
        for k in range(3): d.line([x+5+k*3,y+11,x+3+k*3,y+14],fill=RAIN)
def P(d,pts,c):
    for x,y in pts: d.point((x,y),fill=c)
def thermo(d,x,y,c): d.line([x+3,y,x+3,y+4],fill=c); d.rectangle([x+2,y+4,x+4,y+6],fill=c)
def drop(d,x,y,c): d.point((x+3,y),fill=c); d.line([x+2,y+1,x+4,y+1],fill=c); d.line([x+1,y+2,x+5,y+2],fill=c); d.rectangle([x+1,y+3,x+5,y+5],fill=c); d.line([x+2,y+6,x+4,y+6],fill=c)
def windi(d,x,y,c): d.line([x,y+1,x+4,y+1],fill=c); d.point((x+5,y),fill=c); d.line([x+1,y+3,x+6,y+3],fill=c); d.line([x,y+5,x+3,y+5],fill=c); d.point((x+4,y+6),fill=c)
def umb(d,x,y,c): d.line([x+2,y,x+4,y],fill=c); d.line([x+1,y+1,x+5,y+1],fill=c); d.line([x,y+2,x+6,y+2],fill=c); d.line([x+3,y+3,x+3,y+5],fill=c); d.point((x+2,y+6),fill=c)
def sunsm(d,x,y,c):
    d.rectangle([x+2,y+2,x+4,y+4],fill=c); P(d,[(x+3,y),(x+3,y+6),(x,y+3),(x+6,y+3),(x+1,y+1),(x+5,y+1),(x+1,y+5),(x+5,y+5)],c)
def horizon(d,x,y,up,c):
    d.line([x,y+6,x+6,y+6],fill=c); d.rectangle([x+2,y+4,x+4,y+5],fill=c); P(d,[(x+1,y+5),(x+5,y+5)],c)
    P(d,[(x+3,y),(x+2,y+1),(x+4,y+1),(x+3,y+2)] if up else [(x+3,y+2),(x+2,y+1),(x+4,y+1),(x+3,y)],c)
def uvc(u): return (60,200,90) if u<3 else (255,210,0) if u<6 else (255,140,0) if u<8 else (255,60,40) if u<11 else (190,90,255)
def tri(d,x,y,up,c):
    P(d,[(x+2,y),(x+1,y+1),(x+2,y+1),(x+3,y+1),(x,y+2),(x+1,y+2),(x+2,y+2),(x+3,y+2),(x+4,y+2)] if up else [(x,y),(x+1,y),(x+2,y),(x+3,y),(x+4,y),(x+1,y+1),(x+2,y+1),(x+3,y+1),(x+2,y+2)],c)
HI=(255,90,60); LO=(80,150,255); TP=(255,200,80); DT=(0,170,170); W=(255,255,255)
D=dict(code=2,temp=34,hi=41,lo=27,feel=29,hum=62,wind=14,dir="NW",rain=40,uv=2,rise="7:31",set="4:48")
FC=[(2,41,27,40),(61,36,30,80),(71,31,22,60)]
WD=["Wed","Thu","Fri"]
def header(d):
    icon(d,1,1,D['code']); t=str(D['temp']); big=len(t)<=2
    if big: text(d,19,1,t,TP,2,2)
    else: text(d,19,4,t,TP,1,2)
    cx=19+len(t)*(12 if big else 6)+1; d.ellipse([cx-1,(3 if big else 5)-1,cx+1,(3 if big else 5)+1],outline=TP)
    tri(d,47,2,True,HI); text(d,53,1,str(D['hi']),HI); tri(d,47,11,False,LO); text(d,53,9,str(D['lo']),LO)
def details():
    im,d=new(); header(d); center(d,17,"Pt cloudy",(150,150,160)); d.line([4,26,59,26],fill=(40,40,60)); y=28
    thermo(d,1,y,TP); text(d,9,y,str(D['feel']),W); drop(d,32,y,BLUE); text(d,40,y,"%d%%"%D['hum'],W); y+=9
    windi(d,1,y,(150,200,230)); text(d,10,y,"%dmph %s"%(D['wind'],D['dir']),W); y+=9
    umb(d,1,y,BLUE); text(d,9,y,"%d%%"%D['rain'],W); sunsm(d,32,y,uvc(D["uv"])); text(d,40,y,"UV%d"%D['uv'],W); y+=9
    horizon(d,1,y,True,(255,170,0)); text(d,9,y,D['rise'],W); horizon(d,32,y,False,(255,90,60)); text(d,40,y,D['set'],W)
    return im
def forecast(days):
    im,d=new(); cw=64//days
    for i in range(days):
        x0=i*cw; c,h,l,r=FC[i]
        if i: d.line([x0,3,x0,60],fill=(40,40,60))
        text(d,x0+(cw-17)//2,3,WD[i],W if i==0 else DT); icon(d,x0+(cw-15)//2,13,c)
        hs,ls=str(h),str(l); text(d,x0+(cw-tw(hs))//2,31,hs,HI); text(d,x0+(cw-tw(ls))//2,40,ls,LO)
        rs="%d%%"%r; rw=tw(rs)
        if cw>=32: w=8+rw; drop(d,x0+(cw-w)//2,51,BLUE); text(d,x0+(cw-w)//2+8,51,rs,BLUE)
        else: text(d,x0+(cw-rw)//2,51,rs,BLUE)
    return im
def crowded():
    im,d=new(); header(d)
    thermo(d,1,18,TP); text(d,9,18,str(D['feel']),W); drop(d,32,18,BLUE); text(d,40,18,"%d%%"%D['hum'],W)
    windi(d,1,27,(150,200,230)); text(d,9,27,"%d%s"%(D['wind'],D['dir']),W); umb(d,32,27,BLUE); text(d,40,27,"%d%%"%D['rain'],W)
    d.line([4,36,59,36],fill=(40,40,60))
    for i in range(2):
        x0=i*32; c,h,l,r=FC[i]
        if i: d.line([x0,38,x0,62],fill=(40,40,60))
        text(d,x0+7,38,WD[i],W if i==0 else DT); icon(d,x0+1,47,c); text(d,x0+18,47,str(h),HI); text(d,x0+18,55,str(l),LO)
    return im
def analog_icon():
    im=analog(0); d=ImageDraw.Draw(im); d.rectangle([20,13,43,43],fill=0); icon(d,24,14,D['code']); center(d,32,"34",TP,1,2); return im
shots=[(details(),"A. Weather now"),(forecast(3),"B. 3-day forecast"),(forecast(2),"C. 2-day forecast"),(crowded(),"D. One screen"),(analog_icon(),"E. Analog center")]
def radio():
    im,d=new(); teal=(0,190,190); d.rectangle([0,0,63,11],fill=teal); center(d,2,"RADIO",(0,0,0))
    center(d,16,"SomaFM",W); center(d,25,"Groove Sal",W)
    center(d,36,"playing",(60,200,90))
    import math
    for i in range(10):
        h=3+int((math.sin(1.0+i*1.7)+1)*0.5*10+(math.sin(2.0+i*0.9)+1)*1.5)
        d.rectangle([2+i*6,62-h,5+i*6,61],fill=teal if i<7 else (255,190,0))
    return im
shots=shots[:4]+[(radio(),"E. Radio screen")]
cols=3; rows=2
W2=Image.new('RGB',(cols*(64*S+20)+20,rows*(64*S+60)+20),(255,255,255)); w=ImageDraw.Draw(W2); f=ImageFont.load_default(size=22)
for i,(im,l) in enumerate(shots):
    x=20+(i%cols)*(64*S+20); y=20+(i//cols)*(64*S+60); W2.paste(led(im),(x,y+36)); w.text((x,y),l,fill=(0,0,0),font=f)
W2.save('../docs/SocialSign_screens_20261223f.png'); print("ok")
