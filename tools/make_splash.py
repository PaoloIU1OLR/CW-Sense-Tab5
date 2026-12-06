import math, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops
random.seed(7); np.random.seed(7)
W,H=1280,720
S=2  # supersampling
w,h=W*S,H*S
# --- sfondo: blu-nero con leggero alone centrale
yy,xx=np.mgrid[0:H,0:W]
cx,cy=640,300
d=np.sqrt(((xx-cx)/700)**2+((yy-cy)/430)**2)
base=np.array([16,20,24],float)
glowc=np.array([10,48,58],float)
t=np.clip(1-d,0,1)**2
bg=(base[None,None,:]*(1-t[...,None])+glowc[None,None,:]*t[...,None])
# griglia tenue tipo circuito
img=Image.fromarray(bg.astype(np.uint8)).resize((w,h))
dr=ImageDraw.Draw(img)
for x in range(0,w,80*S//2):
    dr.line([(x,0),(x,h)],fill=(20,30,36),width=1)
for y in range(0,h,80*S//2):
    dr.line([(0,y),(w,y)],fill=(20,30,36),width=1)

# --- maschera del cervello (vista laterale), in coordinate 1280x720
def E(m,cx,cy,rx,ry,ang=0):
    pts=[]
    for i in range(120):
        a=2*math.pi*i/120
        x=rx*math.cos(a); y=ry*math.sin(a)
        ca,sa=math.cos(ang),math.sin(ang)
        pts.append(((cx+x*ca-y*sa)*S,(cy+x*sa+y*ca)*S))
    m.polygon(pts,fill=255)
mask=Image.new("L",(w,h),0); md=ImageDraw.Draw(mask)
BX,BY=640,270
# cervello: lobi sovrapposti
E(md,BX-20,BY-10,250,150)              # massa principale
E(md,BX-170,BY+20,120,120)             # frontale
E(md,BX+150,BY-20,130,125)             # occipitale
E(md,BX-60,BY-95,190,75)               # parte alta
E(md,BX+30,BY+95,170,60,-0.08)         # temporale
for k in range(9):                     # bozzi (giri) sul bordo superiore
    a=math.pi*(1.05+0.9*k/8)
    E(md,BX-20+235*math.cos(a)*1.02,BY-10+150*math.sin(a)*1.02,48,40)
cer=Image.new("L",(w,h),0); cd=ImageDraw.Draw(cer)
E(cd,BX+175,BY+130,92,55,0.15)         # cervelletto
stem=Image.new("L",(w,h),0); sd=ImageDraw.Draw(stem)
sd.rounded_rectangle([ (BX+70)*S,(BY+120)*S,(BX+118)*S,(BY+235)*S ],radius=22*S,fill=255)
full=ImageChops.lighter(ImageChops.lighter(mask,cer),stem)
M=np.array(full.resize((W,H)))>128

# --- disegno a linee (strato luminoso)
lay=Image.new("RGB",(w,h),(0,0,0)); ld=ImageDraw.Draw(lay)
TEAL=(60,235,205); TEAL2=(63,182,255)
def col(x):  # da verde acqua (sinistra) ad azzurro (destra)
    f=min(1,max(0,(x-BX+260)/520))
    return tuple(int(TEAL[i]*(1-f)+TEAL2[i]*f) for i in range(3))
# contorni: bordo esterno dell'insieme + separazione del cervelletto (senza linee
# dentro il tronco encefalico)
def edge_of(m,wd):
    e=m.filter(ImageFilter.FIND_EDGES).point(lambda v:255 if v>60 else 0)
    return e.filter(ImageFilter.MaxFilter(wd*2+1))
ext=edge_of(full,4)
cerE=edge_of(cer,3)
cerE=ImageChops.multiply(cerE,ImageChops.invert(stem.filter(ImageFilter.MaxFilter(5))))
lay.paste(Image.new("RGB",(w,h),TEAL),(0,0),ext)
lay.paste(Image.new("RGB",(w,h),(40,190,190)),(0,0),cerE)
# solchi (giri) curvi dentro il cervello
for k in range(26):
    x0=random.uniform(BX-250,BX+230); y0=random.uniform(BY-140,BY+110)
    if not M[int(y0),int(x0)]: continue
    pts=[]; ang=random.uniform(0,math.pi*2); x,y=x0,y0
    for s in range(random.randint(8,16)):
        ang+=random.uniform(-0.8,0.8); x+=9*math.cos(ang); y+=9*math.sin(ang)
        if not (0<=int(y)<H and 0<=int(x)<W and M[int(y),int(x)]): break
        pts.append((x*S,y*S))
    if len(pts)>3: ld.line(pts,fill=tuple(int(c*0.75) for c in col(x0)),width=3,joint="curve")
# righe del cervelletto
for k in range(6):
    yy0=BY+100+k*11
    pts=[((BX+100+i*6)*S,(yy0+8*math.sin(i*0.35)+0.15*i*6*0.4)*S) for i in range(28)]
    pts=[p for p in pts if M[int(p[1]/S)%H,int(p[0]/S)%W]]
    if len(pts)>2: ld.line(pts,fill=(40,170,190),width=2)
# rete neurale: nodi dentro la maschera
nodes=[]
while len(nodes)<120:
    x=random.uniform(BX-270,BX+270); y=random.uniform(BY-170,BY+230)
    if M[int(y),int(x)] and all((x-a)**2+(y-b)**2>26**2 for a,b in nodes): nodes.append((x,y))
for i,(x,y) in enumerate(nodes):
    nb=sorted(range(len(nodes)),key=lambda j:(nodes[j][0]-x)**2+(nodes[j][1]-y)**2)[1:4]
    for j in nb:
        a,b=nodes[j]
        ld.line([(x*S,y*S),(a*S,b*S)],fill=tuple(int(c*0.55) for c in col(x)),width=2)
for x,y in nodes:
    r=random.choice([3,3,4,5])
    ld.ellipse([(x-r)*S,(y-r)*S,(x+r)*S,(y+r)*S],fill=(220,255,250))
# --- segnale Morse che entra da sinistra (C Q = -.-. --.-)
morse="-.. .  .. ..- .---- --- .-.. .-."   # DE IU1OLR
x=70; yM=BY+40
for ch in morse:
    if ch==' ': x+=14; continue
    fade=min(1,(x-60)/300)
    c=tuple(int(v*(0.35+0.65*fade)) for v in TEAL)
    if ch=='.': ld.ellipse([(x)*S,(yM-5)*S,(x+10)*S,(yM+5)*S],fill=c); x+=10+10
    else: ld.rounded_rectangle([(x)*S,(yM-5)*S,(x+30)*S,(yM+5)*S],radius=5*S,fill=c); x+=30+10
    if x>BX-300: break
# linea che collega al cervello
ld.line([(x*S,yM*S),((BX-262)*S,yM*S)],fill=(40,140,130),width=2)
ld.ellipse([(BX-268)*S,(yM-6)*S,(BX-256)*S,(yM+6)*S],fill=TEAL)
# testo decodificato che esce a destra
fm=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",26*S)
ld.line([((BX+262)*S,(BY-40)*S),((BX+300)*S,(BY-40)*S)],fill=(40,120,170),width=2)
ld.ellipse([(BX+256)*S,(BY-46)*S,(BX+268)*S,(BY-34)*S],fill=TEAL2)
words=[("DE",(111,200,255)),("IU1OLR",(255,209,102))]
tx=BX+308
for wd,c in words:
    ld.text((tx*S,(BY-56)*S),wd,font=fm,fill=c); tx+=fm.getlength(wd+" ")/S

# bagliore: sfoca e somma
glow=lay.filter(ImageFilter.GaussianBlur(14*S))
glow2=lay.filter(ImageFilter.GaussianBlur(4*S))
out=ImageChops.add(img,ImageChops.multiply(glow,Image.new("RGB",(w,h),(255,255,255))).point(lambda v:int(v*1.6)))
out=ImageChops.add(out,glow2)
out=ImageChops.add(out,lay)

# --- scritta CW SENSE
F=ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf",118*S)
d2=ImageDraw.Draw(out)
t1,t2="CW ","SENSE"
w1=F.getlength(t1); w2=F.getlength(t2)
x0=(w-(w1+w2))/2; y0=505*S
# ombra
sh=Image.new("L",(w,h),0); ImageDraw.Draw(sh).text((x0,y0),t1+t2,font=F,fill=200)
sh=sh.filter(ImageFilter.GaussianBlur(10*S))
out.paste(Image.new("RGB",(w,h),(0,0,0)),(0,0),sh)
d2=ImageDraw.Draw(out)
d2.text((x0,y0),t1,font=F,fill=(240,244,246))
# SENSE con sfumatura verde acqua -> azzurro e leggero bagliore
tm=Image.new("L",(w,h),0); ImageDraw.Draw(tm).text((x0+w1,y0),t2,font=F,fill=255)
grad=Image.new("RGB",(w,h)); gd=np.zeros((h,w,3),np.uint8)
xs=np.linspace(0,1,w)[None,:]
for i in range(3): gd[...,i]=(TEAL[i]*(1-xs)+TEAL2[i]*xs).astype(np.uint8)
grad=Image.fromarray(gd)
tg=Image.new("RGB",(w,h),(0,0,0)); tg.paste(grad,(0,0),tm)
out=ImageChops.add(out,tg.filter(ImageFilter.GaussianBlur(8*S)).point(lambda v:int(v*0.6)))
out.paste(grad,(0,0),tm)
out=out.resize((W,H),Image.LANCZOS)
out.save("splash_cwsense.png"); out.save("splash_cwsense.jpg",quality=88)
