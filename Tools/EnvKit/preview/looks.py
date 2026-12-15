import numpy as np, json
from PIL import Image
T='tex/'
LOOKS={"WallPaint":("ShelterWall",0xd9cfb2,300),"WallBand":("ShelterWall",0x4e7d74,300),"CinderBlock":("CinderBlock",0xcfc6ae,200),
"Concrete":("Concrete",0xffffff,400),"ConcreteDark":("Concrete",0x8d887f,400),"FloorTile":("FloorTile",0xffffff,200),
"SteelGrey":("RivetSteel",0x6c7177,100),"SteelBlue":("RivetSteel",0x34587a,100),"SteelYellow":("RivetSteel",0xc8971c,100),
"SteelMint":("RivetSteel",0x7fa596,100),"Rust":("Rust",0xffffff,100),"Copper":("Rust",0xd99a6a,100),"Wood":("Wood",0xffffff,100),
"Hazard":("Hazard",0xffffff,100),"Screen":("Concrete",0x101410,100)}
lin=lambda a:np.where(a<=.04045,a/12.92,((a+.055)/1.055)**2.4)
srgb=lambda a:np.where(a<=.0031308,a*12.92,1.055*np.power(np.clip(a,0,1),1/2.4)-.055)
for k,(s,t,tile) in LOOKS.items():
    bc=lin(np.asarray(Image.open(T+f'T_{s}_BC.png').convert('RGB'),np.float32)/255)
    try: m=np.asarray(Image.open(T+f'T_{s}_M.png'),np.float32)[...,None]/255
    except FileNotFoundError: m=np.ones(bc.shape[:2]+(1,),np.float32)
    tint=lin(np.array([(t>>16&255)/255,(t>>8&255)/255,(t&255)/255],np.float32))
    Image.fromarray((srgb(bc*(1+(tint-1)*m))*255+.5).astype(np.uint8)).resize((512,512)).save(f'look_{k}.jpg',quality=88)
json.dump({k:[v[0],v[2]] for k,v in LOOKS.items()},open('looks.json','w'))
