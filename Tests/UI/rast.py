import sys, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H=1920,1080
def bg():
    try:
        im=Image.open(sys.argv[3] if len(sys.argv)>3 else '').convert('RGB').resize((W,H))
    except Exception:
        im=Image.new('RGB',(W,H),(60,64,70))
    return np.asarray(im).astype(np.float32)/255
img=bg()
FB='/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
FR='/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf'
def tri(p,c):
    xs=[p[0],p[2],p[4]]; ys=[p[1],p[3],p[5]]
    x0,x1=int(max(0,np.floor(min(xs)))),int(min(W,np.ceil(max(xs)))); y0,y1=int(max(0,np.floor(min(ys)))),int(min(H,np.ceil(max(ys))))
    if x1<=x0 or y1<=y0: return
    X,Y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5)
    (ax,ay,bx,by,cx,cy)=p
    d=(by-cy)*(ax-cx)+(cx-bx)*(ay-cy)
    if abs(d)<1e-9: return
    l0=((by-cy)*(X-cx)+(cx-bx)*(Y-cy))/d; l1=((cy-ay)*(X-cx)+(ax-cx)*(Y-cy))/d; l2=1-l0-l1
    m=(l0>=-1e-6)&(l1>=-1e-6)&(l2>=-1e-6)
    col=l0[...,None]*np.array(c[0:4])+l1[...,None]*np.array(c[4:8])+l2[...,None]*np.array(c[8:12])
    a=col[...,3:4]*m[...,None]
    reg=img[y0:y1,x0:x1]; img[y0:y1,x0:x1]=reg*(1-a)+col[...,:3]*a
def rect(x,y,w,h,c):
    tri([x,y,x+w,y,x+w,y+h],c*3); tri([x,y,x+w,y+h,x,y+h],c*3)
def line(x0,y0,x1,y1,t,c):
    d=np.array([x1-x0,y1-y0]); n=np.linalg.norm(d)
    if n<1e-6: return
    o=np.array([-d[1],d[0]])/n*t/2
    a=[x0+o[0],y0+o[1]]; b=[x1+o[0],y1+o[1]]; cc=[x1-o[0],y1-o[1]]; dd=[x0-o[0],y0-o[1]]
    tri(a+b+cc,c*3); tri(a+cc+dd,c*3)
texts=[]
for ln in open(sys.argv[1]):
    k=ln.split(' ',1)[0]; r=ln.rstrip('\n').split(' ')
    if k=='G': v=list(map(float,r[1:])); tri(v[:6],v[6:])
    elif k=='R': v=list(map(float,r[1:])); rect(*v[:4],v[4:])
    elif k=='L': v=list(map(float,r[1:])); line(*v[:5],v[5:])
    elif k=='T':
        v=list(map(float,r[1:9])); s=' '.join(r[9:])
        # flush pending raster into a PIL layer for text
        pil=Image.fromarray((np.clip(img,0,1)*255).astype(np.uint8)).convert('RGBA')
        layer=Image.new('RGBA',(W,H),(0,0,0,0)); d=ImageDraw.Draw(layer)
        f=ImageFont.truetype(FB,max(1,int(v[2]*0.82)))
        col=tuple(int(255*min(1,x)) for x in v[4:7])+(int(255*min(1,v[7])),)
        if v[3]: d.text((v[0]+1,v[1]+2+v[2]*.1),s,font=f,fill=(0,0,0,int(140*v[7])))
        d.text((v[0],v[1]+v[2]*.1),s,font=f,fill=col)
        pil=Image.alpha_composite(pil,layer); img=np.asarray(pil.convert('RGB')).astype(np.float32)/255
Image.fromarray((np.clip(img,0,1)*255).astype(np.uint8)).save(sys.argv[2])
