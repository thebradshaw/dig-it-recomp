# Draws the program's icon, the digger in the caves as new pixel art, and writes icon.png and icon.ico.
# The shapes are drawn here; no picture from the game's files is used.
#   pip install numpy scipy pillow && python3 tools/icon.py res
import io,struct,sys
import numpy as np
from math import *
from PIL import Image,ImageDraw
from scipy import ndimage as nd
def size(n,scale=1,ox=0,oy=0):  # the picture's size, and which part of the drawing it shows
    global N,Y,X,K,OX,OY,I,J,DITHER,FIG
    N,K,OX,OY=n,scale,ox,oy; I,J=np.mgrid[0:N,0:N]; X=J/K+OX; Y=I/K+OY
    X=X+.5/K; Y=Y+.5/K; DITHER=np.array([[-.375,.125],[.375,-.125]])[I%2,J%2]; FIG=np.zeros((N,N),bool)
def hx(h): return np.array([int(h[i:i+2],16) for i in(0,2,4)]+[255],float)
R=lambda s:[hx(h) for h in s.split()]
# colors from dark to light, the shadows leaning to the cave's blue
GR=R('04241c 063c22 0a5a26 0f7c28 1ca22e 3cc43c 74e058 b4f58a'); BL=R('0c0e50 14178a 1c23b8 2834de 3a48ee 6074ff 94a6ff'); LB=R('1e1f6c 34369a 5054c4 6e76e2 8f9af6 b2beff d8e2ff')
SK=R('5e2a3a 984a46 c97458 e89a74 fbbb92 ffd8b4 ffeed6'); ST=R('1c2444 3a4668 5f6e90 8a9ab6 b4c1d4 dce5f0 ffffff'); YE=R('3e1c10 74390e a8640e d8941a f8c034 ffe272 fff8c8')
PU=R('1c0a5c 3c149c 6426cc 8e4aee b880ff'); MA=R('3a1448 6c2a6c a04a90 cc76b4 eea8d4'); CY=R('0a3458 14608e 2a94bc 62cce4 c4f6ff'); RE=R('6a0c20 c81e2c ff5a48 ffc0a0')
def poly(p,s=8):
    i=Image.new('L',(N*s,N*s)); ImageDraw.Draw(i).polygon([((x-OX)*K*s,(y-OY)*K*s) for x,y in p],fill=255); return np.array(i.resize((N,N),Image.BOX))>127
def ell(cx,cy,rx,ry): return ((X-cx)/rx)**2+((Y-cy)/ry)**2<=1
def smooth(pts,k=10):  # a closed curve through the points
    P=np.array(pts,float);n=len(P);o=[]
    for i in range(n):
        a,b,c,d=(P[(i+j)%n] for j in(-1,0,1,2))
        for t in np.arange(k)/k: o.append(.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return poly(o)
def curve(pts,k=14):  # points along a smooth open line
    P=np.array(pts,float);n=len(P);o=[]
    for i in range(n-1):
        a,b,c,d=(P[min(max(i+j,0),n-1)] for j in(-1,0,1,2))
        for t in np.arange(k)/k: o.append(.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return o+[P[-1]]
def seg(a,b,w0,w1=None):
    w1=w0 if w1 is None else w1; a=np.array(a,float);b=np.array(b,float);d=b-a;n=np.array([-d[1],d[0]])/hypot(*d)
    return poly([a+n*w0,b+n*w1,b-n*w1,a-n*w0])
def cap(a,b,r0,r1): return seg(a,b,r0,r1)|ell(*a,r0,r0)|ell(*b,r1,r1)
def S(c,m,ramp,rd,amb=.5,k=.5,shade=True,d=.8,tex=0):
    # Fills a shape in the ramp's few colors, lit from the upper left. There are no outlines:
    # a shape stands out by the shade it throws on what is behind it.
    if shade:
        s=np.zeros((N,N),bool); w=max(1,round(N/64))
        for i in range(w+1): s|=nd.shift(m,(i,i),order=0,output=np.uint8,mode='constant')>0
        s|=nd.binary_dilation(m); s&=FIG&~m; c[s,:3]=c[s,:3]*[.50,.50,.62]
    rd=max(1.5,rd*K); h=np.minimum(nd.distance_transform_edt(np.pad(m,4)),rd)/rd; h=nd.gaussian_filter(np.sqrt(1-(1-h)**2)*rd,.011*N+.2)
    gy,gx=(g[4:-4,4:-4] for g in np.gradient(h)); v=amb+k*(gx*.55+gy*.7)/np.sqrt(1+gx**2+gy**2)
    if tex: v=v+tex*(nd.gaussian_filter(np.random.RandomState(5).rand(N,N),(.7,.7))-.5)
    n=len(ramp); c[m]=np.array(ramp)[np.clip(np.floor(v*n+d*DITHER),0,n-1).astype(int)[m]]; FIG[m]=True
def rim(c,m,where,col,dx,dy):  # light from the cave along an edge
    e=m&~(nd.shift(m,(-dy,-dx),order=0,output=np.uint8,mode='constant')>0)&where; c[e]=col
def line(c,pts,col,within=None,w=5):
    m=np.zeros((N,N),bool); P=curve(pts)
    for a,b in zip(P,P[1:]):
        for t in(0,.25,.5,.75): q=a+(b-a)*t; m|=ell(q[0],q[1],w,w)
    if within is not None: m&=within
    c[m]=col
def groove(c,pts,ramp,within,lo=1,hi=-3):  # a seam: a dark line with a lit edge below it
    line(c,[(x+5,y+5) for x,y in pts],ramp[hi],within,3.8); line(c,pts,ramp[lo],within,3.8)
def px(c,x,y,col,w=1,h=1):  # single pixels
    j,i=int((x-OX)*K),int((y-OY)*K); c[i:i+h,j:j+w]=col
def rivet(c,x,y): px(c,x,y,ST[1],2,2); px(c,x,y,ST[6])
def corners(cut):
    m=np.ones((N,N),bool)
    for k,w in enumerate(cut): m[k,:w]=m[k,-w:]=m[-1-k,:w]=m[-1-k,-w:]=False
    return m

def cave(c):  # dim rock in deep blue, kept quiet
    rs=np.random.RandomState(11); g=lambda s:(lambda a:(a-a.mean())/a.std())(nd.gaussian_filter(rs.rand(N,N),s,mode='wrap'))
    v=.86-np.hypot((X-520)/900,(Y-500)/860)*1.35+.045*g((9,2.2))+.03*g((3,1)); wall=R('02040f 040a20 071234 0b1f50 123270 1d4a8c')
    c[:]=np.array(wall)[np.clip(np.floor(v*7+.9*DITHER),0,5).astype(int)]
    for x,w,b in((40,120,560),(215,60,170),(330,40,90),(730,55,130),(850,90,330),(985,110,660)):  # hanging rock
        m=smooth([(x-w,-80),(x+w,-80),(x+w*.55,b*.45),(x+w*.12,b),(x-w*.12,b*.98),(x-w*.5,b*.5)]); u=.42-(X-x)/w*.30-Y/1500+.05*g((6,1)); c[m]=np.array(wall)[np.clip(np.floor(u*6+.8*DITHER),0,4).astype(int)[m]]
    top=884+10*np.sin(X/47)+6*np.sin(X/19+1); f=Y>top; u=.78-(Y-top)/190-np.abs(X-520)/1500+.05*g((1,3)); fl=R('03121f 062236 0a3a50 10566c 1c7a8c 3aa4ac')
    c[f]=np.array(fl)[np.clip(np.floor(u*6+.9*DITHER),0,5).astype(int)[f]]; s=ell(535,934,215,24)&f; c[s,:3]=c[s,:3]*.45
def head(c):
    fine=N>=100
    face=smooth([(420,255),(645,255),(650,280),(676,300),(668,326),(622,336),(622,352),(606,378),(570,398),(500,404),(440,390),(415,330)]); S(c,face,SK,80,amb=.66,k=.48,d=.6)
    m=face&(Y<290); c[m]=SK[2]; c[face&(Y>=290)&(Y<298)]=SK[3]; c[ell(646,300,17,7)&face]=SK[5]; c[ell(634,328,18,6)&face]=SK[2]
    c[ell(488,334,28,20)&face]=hx('f58a78'); c[ell(480,327,13,8)&face]=hx('ffb49c')
    if fine: px(c,542,344,SK[0]); px(c,549,351,SK[0],5); px(c,586,344,SK[0])  # a small smile
    else: px(c,558,352,SK[1],2); px(c,585,339,SK[1])
    sh=smooth([(655,200),(632,140),(580,100),(500,80),(420,84),(350,115),(304,170),(288,240),(304,310),(344,358),(396,392),(448,398),(456,355),(432,318),(424,265),(440,215),(520,195)]); S(c,sh,GR,150,amb=.50,k=.66)
    if fine:
        groove(c,[(642,172),(585,122),(505,104),(425,110),(362,142),(326,196),(318,256),(338,318),(392,366)],GR,sh); groove(c,[(478,84),(452,140),(446,196)],GR,sh); groove(c,[(292,236),(350,250),(412,240)],GR,sh)
        line(c,[(428,262),(436,320),(458,372)],GR[1],sh,7); line(c,[(416,262),(424,324),(446,384)],GR[5],sh,4)
        for x,y in((548,128),(500,122),(404,136),(362,172),(344,222),(350,284),(376,330),(410,360)): rivet(c,x,y)
        c[smooth([(366,158),(400,128),(430,124),(414,142),(384,164),(362,196),(352,196)])]=GR[7]
        rim(c,sh,(Y>250)&(X<420),hx('1c6a8a'),-1,1)
    v=smooth([(442,200),(500,186),(590,176),(655,176),(690,212),(686,256),(655,280),(560,278),(480,276),(440,250)]); S(c,v,ST,60,amb=.55,k=.55,d=.4)
    if fine:  # the visor mirrors the cave
        f=nd.binary_erosion(v,iterations=2); w=Y-4*np.sin(X/16)-3*np.sin(X/7)
        for y0,col in((188,ST[5]),(200,ST[6]),(214,ST[5]),(224,ST[4]),(232,hx('1c2c6c')),(240,hx('2c4a98')),(249,hx('4a7cbc')),(259,hx('8cc0dc'))): c[f&(w>=y0+(X-560)*-.05)]=col
        for a in(520,546): c[f&(np.abs(X-a+(Y-220)*.45)<(9 if a==520 else 4))]=ST[6]
        line(c,[(672,206),(676,230),(668,256)],CY[4],f,5)
        px(c,650,297,SK[5])
    else: c[smooth([(496,204),(600,194),(630,208),(560,226),(496,232)])]=ST[6]
    S(c,ell(438,228,36,38),ST,30,amb=.45); S(c,ell(438,228,24,25),YE,16,amb=.52,shade=False); c[ell(438,228,12,12)]=RE[1]; px(c,432,221,RE[3])
    S(c,smooth([(534,88),(570,76),(600,98),(598,130),(560,138),(534,118)]),ST[:6],20,amb=.45); S(c,ell(572,106,22,22),YE,20,amb=.72,shade=False); c[ell(577,100,8,8)]=YE[6]
def figure(c):  # the measures are thousandths of the reference picture's width
    # far leg and boot, far hand
    S(c,cap((440,690),(400,790),44,34),BL[:5],60,amb=.35)
    b=cap((398,800),(395,862),40,40)|smooth([(360,850),(420,845),(480,872),(500,905),(480,920),(365,920),(350,890)]); S(c,b,GR[:6],50,amb=.40); c[b&(Y>908)]=ST[1]; line(c,[(362,806),(398,814),(434,806)],YE[2],b,8)
    S(c,ell(655,588,46,34),GR[:6],36,amb=.45)
    # the pack and its hose
    pk=smooth([(300,400),(345,376),(398,400),(404,560),(374,604),(300,604),(268,560),(276,450)]); S(c,pk,ST,56,amb=.48,k=.62); b=pk&(Y>428)&(Y<484); S(c,b,MA,44,amb=.55,shade=False)
    for y in(420,486): c[pk&(Y>y)&(Y<y+9)]=YE[3]; c[pk&(Y>y+9)&(Y<y+15)]=YE[1]
    S(c,ell(336,530,27,27),YE,18,amb=.5); c[ell(336,530,18,18)]=hx('f2f8ff'); line(c,[(336,530),(346,520)],RE[1],None,4)
    for x,y in((300,512),(300,560),(366,572)): rivet(c,x,y)
    P=curve([(345,400),(340,335),(300,302),(245,302),(206,340),(220,392),(246,420),(236,480),(250,540),(304,566)],20); m=np.zeros((N,N),bool)
    for q in P: m|=ell(q[0],q[1],20,20)
    S(c,m,YE,20,amb=.56,k=.6,d=.3); L=0
    for a,b in zip(P,P[1:]):
        g=hypot(*(b-a)); L+=g; n=np.array([-(b-a)[1],(b-a)[0]])/g
        if L>=23: L-=23; line(c,[b-n*19,b+n*19],YE[1],m,3.6)
    # near leg and boot
    l=cap((500,690),(505,770),60,43); S(c,l,LB,60,amb=.46,k=.62); groove(c,[(452,722),(490,734),(530,724)],LB,l); line(c,[(470,762),(500,752)],LB[1],l,4)
    S(c,ell(520,742,30,26),ST,24,amb=.5); rivet(c,514,736)
    b=cap((503,795),(500,855),48,46)|smooth([(455,850),(545,842),(610,862),(655,885),(664,920),(640,936),(460,936),(446,900)]); S(c,b,GR,62,amb=.50,k=.62)
    q=b&(Y<806)&(Y>772); S(c,q,YE,26,amb=.55,shade=False); c[b&(Y>=806)&(Y<813)]=GR[1]
    q=b&(Y>918); c[q]=ST[2]; c[q&(Y<926)]=ST[4]; c[q&(Y>926)&(np.floor(X/22)%2==0)]=ST[0]
    for y in(828,846,864): line(c,[(520,y),(548,y+4)],GR[7],b,3.6)
    groove(c,[(602,866),(590,892),(596,916)],GR,b&(Y<=918)); groove(c,[(462,866),(500,878),(540,866)],GR,b)
    # body
    t=smooth([(405,395),(470,380),(540,395),(578,450),(585,560),(580,640),(540,692),(440,700),(375,660),(365,560),(385,450)]); S(c,t,BL,100,amb=.46,k=.62)
    S(c,smooth([(440,392),(520,390),(548,440),(530,500),(470,500),(445,440)]),PU,44,amb=.52); groove(c,[(498,394),(508,440),(500,498)],PU,t,0,-1); line(c,[(446,396),(480,406),(522,396)],BL[6],t,5)
    groove(c,[(420,668),(470,682),(540,668)],BL,t); line(c,[(392,650),(420,662)],BL[1],t,4)
    b=t&(Y>608)&(Y<640); S(c,b,YE,20,amb=.5); q=poly([(500,602),(546,602),(546,646),(500,646)]); S(c,q,ST,18,amb=.55); c[poly([(512,614),(534,614),(534,634),(512,634)])]=BL[1]
    for x in(400,430,460): px(c,x,622,YE[1])
    head(c)
    # the tool
    g=poly([(452,490),(620,490),(620,562),(452,562)]); S(c,g,ST,42,amb=.48,k=.66); S(c,poly([(560,472),(640,472),(632,488),(568,488)]),ST[:5],10,amb=.5)
    n=poly([(610,484),(690,470),(728,466),(728,588),(690,582),(610,566)]); S(c,n,ST,64,amb=.50,k=.66); line(c,[(660,476),(664,526),(660,576)],ST[1],n,4); line(c,[(668,476),(672,526),(668,576)],ST[5],n,3.6)
    for y in(496,522,548): rivet(c,692,y)
    b=poly([(528,480),(572,480),(572,572),(528,572)]); S(c,b,YE,36,amb=.5,k=.62); line(c,[(550,480),(550,572)],YE[1],b,4)
    b=n&(X>612)&(X<646); S(c,b,CY,40,amb=.62,k=.5,shade=False); c[b&(X>624)&(X<632)]=CY[4]
    e=poly([(722,458),(746,458),(746,596),(722,596)]); S(c,e,YE,40,amb=.52,k=.62); c[poly([(740,480),(750,480),(750,574),(740,574)])]=CY[3]
    S(c,ell(498,514,15,15),RE,12,amb=.6)
    # near arm and hand
    a=cap((428,455),(425,540),47,41)|cap((425,545),(475,575),39,34); S(c,a,LB,52,amb=.50,k=.66)
    groove(c,[(386,520),(420,532),(462,518)],LB,a); line(c,[(400,584),(424,562),(430,540)],LB[1],a,4); line(c,[(440,596),(450,574),(444,550)],LB[1],a,4)
    p=smooth([(380,452),(388,412),(428,396),(468,412),(478,452),(430,466)]); S(c,p,ST,36,amb=.52,k=.62); line(c,[(384,450),(430,462),(474,450)],YE[4],p,5); rivet(c,424,428)
    S(c,seg((466,570),(488,576),38),YE,24,amb=.55)
    h=ell(518,580,40,38)|ell(530,552,28,18); S(c,h,GR,34,amb=.52,k=.66)
    for y in(566,584,602): line(c,[(516,y),(540,y+2),(556,y)],GR[1],h,3.6)
    for y in(556,575,593): px(c,532,y,GR[7],3)
def picture(c,cut): c[~corners(cut)]=0; return Image.fromarray(c.astype('uint8'))
def hero():
    size(128,.138,1.2,46.5); c=np.zeros((N,N,4)); cave(c); figure(c); return picture(c,(14,11,9,8,7,6,5,4,3,3,2,2,1,1))
def small():  # 32 pixels: only the head
    size(32,.0745,272,48); c=np.zeros((N,N,4)); c[:]=hx('0b1c4a'); S(c,smooth([(330,440),(420,392),(520,392),(610,440),(640,560),(300,560)]),BL,60); head(c); return picture(c,(4,2,1,1))
def tiny():  # 16 pixels, by hand
    p={'.':[0]*4,'-':hx('0b1c4a'),'L':GR[6],'G':GR[4],'g':GR[2],'W':ST[6],'w':ST[4],'v':ST[2],'y':YE[4],'s':SK[4],'t':SK[3],'b':hx('f58a78'),'m':SK[2],'u':BL[3]}
    return Image.fromarray(np.array([[p[q] for q in l] for l in '''
.--------------.
-----LLLGyy-----
---LLLGGGyyg----
--LLGGGGGGggg---
-LLGGggggggggg--
-LGGgyyWWWWWWw--
-LGGgyywwwwwwvv-
-GGGgyyvvvvvvvv-
-GGGggttttttt---
-GGGggbssssssst-
-GGGggbbssssst--
--GGgggsssmms---
--gGggggsssst---
----gggguttt----
---uuuuuuuuuu---
.-uuuuuuuuuuuu-.'''.split()]).astype('uint8'))

if __name__=='__main__':
    out=sys.argv[1]; a,b=hero(),small(); near,soft=Image.NEAREST,Image.LANCZOS; big=a.resize((256,256),near); mid=b.resize((256,256),near)
    def at(n): return tiny() if n==16 else b if n==32 else mid.resize((n,n),soft) if n<32 else a.resize((n,n),near) if n in(128,256) else big.resize((n,n),soft)
    def png(i): f=io.BytesIO(); i.save(f,'PNG',optimize=True); return f.getvalue()
    P=[(n,png(at(n))) for n in(16,20,24,32,40,48,64,128,256)]; o=6+16*len(P); h=struct.pack('<3H',0,1,len(P))
    for n,p in P: h+=struct.pack('<4B2H2I',n%256,n%256,0,0,1,32,len(p),o); o+=len(p)
    open(out+'/icon.ico','wb').write(h+b''.join(p for _,p in P)); open(out+'/icon.png','wb').write(P[-1][1])
