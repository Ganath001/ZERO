import numpy as np, json
from PIL import Image
T='tex/'
L={"ConcreteWarm":("Concrete",0xffffff,400,None),"ConcreteRaw":("Concrete",0xd9cdb6,300,None),"ConcreteCeiling":("Concrete",0xb0aca5,400,None),
"ConcreteFloor":("Concrete",0x948d82,400,None),"FloorPlate":("FloorPlate",0x50545a,200,None),"Graphite":("PanelClean",0x464a50,200,None),"GraphiteDark":("PanelClean",0x2a2c30,200,None),
"Titanium":("BrushedMetal",0xc6cacf,100,None),"TealAccent":("PanelClean",0x2a8c88,200,None),"WallPaint":("ShelterWall",0xd9cfb2,300,None),"WallBand":("ShelterWall",0x4e7d74,300,None),"CinderBlock":("CinderBlock",0xcfc6ae,200,None),"FloorTile":("FloorTile",0xffffff,200,None),"SteelGrey":("RivetSteel",0x6c7177,100,None),"SteelBlue":("RivetSteel",0x34587a,100,None),"SteelYellow":("RivetSteel",0xc8971c,100,None),"SteelMint":("RivetSteel",0x7fa596,100,None),"Rust":("Rust",0xffffff,100,None),"Copper":("Rust",0xd99a6a,100,None),
"Wood":("Wood",0xffffff,100,None),"Hazard":("Hazard",0xffffff,100,None),"Screen":("Concrete",0x0e1214,100,(0.25,0.85,1.0)),
"LedTeal":("Concrete",0x0c1a1a,100,(0.2,1.0,0.9)),"LedWarm":("Concrete",0x1a140c,100,(1.0,0.8,0.55))}
lin=lambda a:np.where(a<=.04045,a/12.92,((a+.055)/1.055)**2.4)
srgb=lambda a:np.where(a<=.0031308,a*12.92,1.055*np.power(np.clip(a,0,1),1/2.4)-.055)
for k,(s,t,tile,e) in L.items():
    bc=lin(np.asarray(Image.open(T+f'T_{s}_BC.png').convert('RGB'),np.float32)/255)
    try: m=np.asarray(Image.open(T+f'T_{s}_M.png'),np.float32)[...,None]/255
    except FileNotFoundError: m=np.ones(bc.shape[:2]+(1,),np.float32)
    tint=lin(np.array([(t>>16&255)/255,(t>>8&255)/255,(t&255)/255],np.float32))
    Image.fromarray((srgb(bc*(1+(tint-1)*m))*255+.5).astype(np.uint8)).resize((512,512)).save(f'look_{k}.jpg',quality=88)
json.dump({k:[v[0],v[2],v[3]] for k,v in L.items()},open('looks2.json','w'))
