# Mirrors ZSArena.cpp's shelter build as boxes/cylinders for a three.js preview.
import re, json, math
src=open(__import__('os').path.join(__import__('os').path.dirname(__file__),'..','..','..','Source','ZeroStrike','ZSStillpointLayout.h')).read()
def arr(name):
    m=re.search(r'\b'+name+r'\[\]=\{(.*?)\};',src,re.S); return [tuple(map(float,p)) for p in re.findall(r'\{([\d.]+),([\d.]+)\}',m.group(1))]
names=['Outer','RockBLink','RockBTop','RockEast','RockSouthW','RockSouthE']
runs=['RunAtkL','RunAtkR','RunAtkS','RunDefN','RunDefS','RunDefE','RunMid','RunBLink','RunADoorN','RunADoorS']
blocks=[tuple(map(float,b)) for b in re.findall(r'\{(\d+),(\d+),(\d+),(\d+),([\d.]+)f\}',src)]
lights=arr('Lights'); alarms=arr('Alarms')
PX=9; MC=(560,470); WH=600; WT=100; PS=150
def W(p): return (-(p[1]-MC[1])*PX,(p[0]-MC[0])*PX)
def P(w): return (w[1]/PX+MC[0], -w[0]/PX+MC[1])
def inpoly(p,poly):
    x,y=p; c=False; n=len(poly)
    for i in range(n):
        a,b=poly[i],poly[(i+1)%n]
        if (a[1]>y)!=(b[1]>y) and x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0]: c=not c
    return c
S=[]
def box(c,s,yaw,look,rot=None): S.append(dict(t='b',c=c,s=s,yaw=yaw,look=look,rot=rot))
def cyl(c,s,rot,look): S.append(dict(t='c',c=c,s=s,rot=rot,look=look))
def run(a,b,bot,h,w,look,over=0,off=0):
    A,B=W(a),W(b); dx,dy=B[0]-A[0],B[1]-A[1]; L=math.hypot(dx,dy)
    if L<1: return
    d=(dx/L,dy/L); r=(-d[1],d[0]); m=((A[0]+B[0])/2+r[0]*off,(A[1]+B[1])/2+r[1]*off)
    box((m[0],m[1],bot+h/2),(L+over,w,h),math.degrees(math.atan2(dy,dx)),look)
def wall(poly,closed,rock):
    segs=len(poly) if closed else len(poly)-1
    for i in range(segs):
        a,b=poly[i],poly[(i+1)%len(poly)]
        run(a,b,0,WH,WT,'CinderBlock' if rock else 'WallPaint',WT)
        run(a,b,0,120,WT+4,'WallBand',WT-30); run(a,b,0,18,WT+10,'SteelGrey',WT-30)
        run(a,b,118,6,WT+8,'SteelGrey',WT-30); run(a,b,WH-35,14,WT+10,'SteelGrey',WT-30)
        A,B=W(a),W(b); L=math.hypot(B[0]-A[0],B[1]-A[1]); t=300
        while t<L-150:
            s=(a[0]+(b[0]-a[0])*t/L,a[1]+(b[1]-a[1])*t/L)
            run(s,(s[0]+(b[0]-a[0])/L*.5,s[1]+(b[1]-a[1])/L*.5),0,WH,WT+12,'SteelGrey',22); t+=300
    for p in poly:
        c=W(p); box((c[0],c[1],WH/2),(PS,PS,WH),0,'Concrete'); box((c[0],c[1],45),(PS+8,PS+8,90),0,'Hazard'); box((c[0],c[1],WH-40),(PS+16,PS+16,20),0,'SteelGrey')
polys=[arr(n) for n in names]
for i,p in enumerate(polys): wall(p,True,i>0)
for n in runs: wall(arr(n),False,False)
lo,hi=W((30,870)),W((1100,30)); mid=((lo[0]+hi[0])/2,(lo[1]+hi[1])/2); sp=(hi[0]-lo[0],hi[1]-lo[1])
box((mid[0],mid[1],-25),(sp[0],sp[1],50),0,'Concrete'); box((mid[0],mid[1],WH+25),(sp[0],sp[1],50),0,'ConcreteDark')
x=lo[0]+250
while x<=hi[0]: box((x,mid[1],WH-22),(35,sp[1],45),0,'SteelGrey'); x+=500
def tile(l,t,r,b):
    c=W(((l+r)/2,(t+b)/2)); box((c[0],c[1],.5),((b-t)*PX,(r-l)*PX,1),0,'FloorTile')
tile(285,70,440,305); tile(240,105,490,260); tile(745,625,900,850); tile(710,680,955,800)
for sp_ in [(128,660),(1022,355)]:
    c=W(sp_); box((c[0],c[1],.8),(1000,1000,1.2),0,'FloorTile')
# site paint
def stroke(a,b,w,col): run(a,b,0,1.6,w,col,w)
for poly in [arr('SiteB'),arr('SiteA')]:
    for i in range(len(poly)): stroke(poly[i],poly[(i+1)%len(poly)],12,'#ff6a10')
def room_side(poly,i,inside):
    A,B=W(poly[i]),W(poly[(i+1)%len(poly)]); dx,dy=B[0]-A[0],B[1]-A[1]; L=math.hypot(dx,dy)
    r=(-dy/L,dx/L); pr=((A[0]+B[0])/2+r[0]*150,(A[1]+B[1])/2+r[1]*150)
    return 1 if inpoly(P(pr),poly)==inside else -1
# pipes
for wi,two in [(0,True),(3,False)]:
    poly=polys[wi]
    for i in range(len(poly)):
        side=room_side(poly,i,wi==0); a,b=poly[i],poly[(i+1)%len(poly)]
        for h,off,d,look,on in [(520,WT/2+20,22,'Rust',True),(478,WT/2+16,14,'Copper',two)]:
            if not on: continue
            A,B=W(a),W(b); dx,dy=B[0]-A[0],B[1]-A[1]; L=math.hypot(dx,dy)
            if L<200: continue
            r=(-dy/L,dx/L); m=((A[0]+B[0])/2+r[0]*off*side,(A[1]+B[1])/2+r[1]*off*side)
            cyl((m[0],m[1],h),(d,d,L-160),(90,math.degrees(math.atan2(dy,dx)),0),look)
# cover
steel=['SteelBlue','SteelMint','SteelYellow']
for k,(l,t,r,b,h) in enumerate(blocks):
    c=W(((l+r)/2,(t+b)/2)); s=((b-t)*PX,(r-l)*PX,h*100); lg=max(s[0],s[1])
    if lg<=320:
        box((c[0],c[1],s[2]/2),s,0,'Wood')
        for q in range(4): box((c[0]+(1 if q&1 else -1)*(s[0]/2-4),c[1]+(1 if q&2 else -1)*(s[1]/2-4),s[2]/2),(12,12,s[2]+2),0,'SteelGrey')
        box((c[0],c[1],s[2]*.5),(s[0]+3,s[1]+3,10),0,'SteelGrey')
    elif lg<=600:
        box((c[0],c[1],s[2]/2),s,0,steel[k%3]); box((c[0],c[1],s[2]+2),(s[0]+6,s[1]+6,6),0,'SteelGrey'); box((c[0],c[1],10),(s[0]+4,s[1]+4,20),0,'Hazard')
    else:
        box((c[0],c[1],s[2]/2),s,0,'Concrete'); box((c[0],c[1],s[2]-10),(s[0]+4,s[1]+4,20),0,'Hazard')
# props
class Spot:
    def __init__(s,face,along,out,yaw): s.f,s.a,s.o,s.yaw=face,along,out,yaw
    def at(s,A,O,Z): return (s.f[0]+s.a[0]*A+s.o[0]*O,s.f[1]+s.a[1]*A+s.o[1]*O,Z)
def lockers(s,n=3):
    for k in range(n):
        A=(k-(n-1)*.5)*52; box(s.at(A,15,99),(30,50,182),s.yaw,'SteelMint')
        for v in range(3): box(s.at(A,30.5,170-v*7),(2,30,3),s.yaw,'#1a1c1d')
        box(s.at(A+17,31,110),(3,3,16),s.yaw,'SteelGrey')
    box(s.at(0,16,4),(32,n*52+4,8),s.yaw,'SteelGrey')
def console(s):
    box(s.at(0,14,58),(28,140,116),s.yaw,'SteelGrey'); box(s.at(0,20,121),(26,140,8),s.yaw,'SteelMint',rot=(-20,s.yaw,0))
    box(s.at(0,16,168),(30,64,50),s.yaw,'SteelMint'); box(s.at(0,31.5,170),(2,50,36),s.yaw,'Screen')
    for k,c in enumerate(['#d03a2a','#3ad06a','#e0b030','#3a8ad0']): box(s.at(-45+k*30,27,126),(6,10,4),s.yaw,c)
def barrels(s,seed):
    n=2+seed%2
    for k in range(n):
        c=s.at((k-(n-1)*.5)*56,27,0); body=['SteelBlue','Rust','SteelYellow'][(seed+k)%3]
        cyl((c[0],c[1],45),(50,50,90),(0,0,0),body)
        for z in (28,62): cyl((c[0],c[1],z),(53,53,4),(0,0,0),'SteelGrey')
        cyl((c[0],c[1],91),(46,46,2),(0,0,0),'SteelGrey')
def shelf(s,seed):
    for A in (-92,92):
        for O in (3,29): box(s.at(A,O,100),(4,4,200),s.yaw,'SteelGrey')
    for L in range(3):
        Z=40+L*60; box(s.at(0,16,Z),(30,188,4),s.yaw,'Wood')
        for k in range(3):
            H=(seed*7+L*5+k*3)%5
            if H==0: continue
            w,ht=24+H*3,18+H*4; box(s.at(-60+k*60+(H-2)*4,15,Z+2+ht/2),(24,w,ht),s.yaw+(H-2)*4,'Wood' if H%2 else 'SteelBlue')
def vault(s,door):
    Z=235; ax=(90,s.yaw,0)
    cyl(s.at(0,6,Z),(470,470,12),ax,'Rust'); cyl(s.at(0,10,Z),(420,420,8),ax,'SteelGrey'); cyl(s.at(0,20,Z),(390,390,20),ax,door); cyl(s.at(0,34,Z),(110,110,14),ax,'SteelGrey')
    for k in range(3): box(s.at(0,32,Z),(8,300,16),s.yaw,'SteelGrey',rot=(0,s.yaw,k*60))
    for k in range(12):
        R=math.radians(k*30); cyl(s.at(math.cos(R)*170,32,Z+math.sin(R)*170),(20,20,8),ax,'SteelGrey')
    for H in (-110,110): box(s.at(232,22,Z+H),(36,40,60),s.yaw,'SteelGrey')
    box(s.at(0,14,4),(28,480,8),s.yaw,'Hazard')
f=W((125,730)); vault(Spot((f[0]+50,f[1]),(0,1),(1,0),0),'SteelYellow')
f=W((1022,265)); vault(Spot((f[0]-50,f[1]),(0,-1),(-1,0),180),'SteelBlue')
keep=[W(a) for a in alarms]+[W(p) for p in [(157,220),(600,372),(1078,600),(360,697),(85,575),(175,575),(985,450),(1065,450),(128,660),(1022,355),(125,730),(1022,265)]]
for wi in range(6):
    poly=polys[wi]
    for i in range(len(poly)):
        A,B=W(poly[i]),W(poly[(i+1)%len(poly)]); dx,dy=B[0]-A[0],B[1]-A[1]; L=math.hypot(dx,dy)
        if L<900: continue
        d=(dx/L,dy/L); sd=room_side(poly,i,wi==0); o=(-d[1]*sd,d[0]*sd); t=380
        while t<L-380:
            face=(A[0]+d[0]*t+o[0]*WT/2,A[1]+d[1]*t+o[1]*WT/2)
            if all((k[0]-face[0])**2+(k[1]-face[1])**2>=450**2 for k in keep):
                s=Spot(face,d,o,math.degrees(math.atan2(o[1],o[0]))); H=(wi*131+i*37+int(t)//7)%7
                if H in (0,4): lockers(s)
                elif H==1: console(s)
                elif H in (2,5): barrels(s,H+i)
                elif H==3: shelf(s,i+wi)
            t+=720
# lights: housings, tubes; alarms; breakers
L=[]
for i,p in enumerate(lights):
    c=W(p); box((c[0],c[1],WH-6),(44,200,10),0,'SteelGrey'); box((c[0],c[1],WH-13),(26,180,5),0,'Tube'); L.append((c[0],c[1],WH-45))
for p in alarms:
    c=W(p); box((c[0],c[1],320),(40,40,40),0,'#ff2020')
for (bp,fc) in [((157,220),(1,0)),((600,372),(0,1)),((1078,600),(-1,0)),((360,697),(0,1))]:
    c=W(bp); fw=W((bp[0]+fc[0],bp[1]+fc[1])); yaw=math.degrees(math.atan2(fw[1]-c[1],fw[0]-c[0]))
    box((c[0],c[1],150),(20,90,120),yaw,'SteelGrey')
# spawn barriers
for bar in [((85,575),(175,575)),((985,450),(1065,450))]:
    for e in bar: c=W(e); box((c[0],c[1],160),(25,25,320),0,'Hazard')
json.dump(dict(shapes=S,lights=L),open(__import__('os').path.join(__import__('os').path.dirname(__file__),'scene.json'),'w'))
print(len(S),'shapes',len(L),'lights')
