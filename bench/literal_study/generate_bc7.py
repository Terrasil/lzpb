import numpy as np
from PIL import Image
from skimage import data
from pathlib import Path
import struct, math
P=Path(__file__).parent
W,H=3840,2160
weights=np.array([0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64],dtype=np.int32)
def dds_header(w,h):
 return b'DDS '+struct.pack('<31I',124,0x81007,h,w,w*h,0,1,*([0]*11),32,4,0x30315844,0,0,0,0,0,0x1000,0,0,0,0)+struct.pack('<5I',98,3,0,1,0)
def encode(im,name):
 arr=np.asarray(im.convert('RGB')); blocks=arr.reshape(H//4,4,W//4,4,3).transpose(0,2,1,3,4).reshape(-1,16,3); result=[]; expected=[]
 for start in range(0,len(blocks),8192):
  x=blocks[start:start+8192].astype(np.int32); n=len(x); ids=np.arange(n)
  lum=x@np.array([54,183,19]); a=x[ids,lum.argmin(1)]; b=x[ids,lum.argmax(1)]
  for it in range(2):
   a=np.clip(np.rint((a-1)/2),0,127).astype(np.int32)*2+1; b=np.clip(np.rint((b-1)/2),0,127).astype(np.int32)*2+1
   d=b-a; t=np.clip(((x-a[:,None,:])*d[:,None,:]).sum(2)/np.maximum((d*d).sum(1)[:,None],1),0,1)
   idx=np.abs(t[:,:,None]*64-weights[None,None,:]).argmin(2)
   if it==1: break
   t=weights[idx]/64; u=1-t; uu=(u*u).sum(1); tt=(t*t).sum(1); ut=(u*t).sum(1); det=uu*tt-ut*ut; valid=det>1e-8; det=np.where(valid,det,1)
   ux=(u[:,:,None]*x).sum(1); tx=(t[:,:,None]*x).sum(1)
   a=np.where(valid[:,None],(tt[:,None]*ux-ut[:,None]*tx)/det[:,None],a); b=np.where(valid[:,None],(uu[:,None]*tx-ut[:,None]*ux)/det[:,None],b)
  flip=idx[:,0]>=8; a,b=np.where(flip[:,None],b,a),np.where(flip[:,None],a,b); idx=np.where(flip[:,None],15-idx,idx)
  lo=np.full(n,64,dtype=np.uint64); hi=np.zeros(n,dtype=np.uint64)
  def put(v,pos,bits):
   v=np.asarray(v,dtype=np.uint64)
   if pos<64:
    lo[:] |= v<<np.uint64(pos)
    if pos+bits>64: hi[:] |= v>>np.uint64(64-pos)
   else: hi[:] |= v<<np.uint64(pos-64)
  for c in range(3):
   put(a[:,c]>>1,7+14*c,7);put(b[:,c]>>1,14+14*c,7)
  put(127,49,7);put(127,56,7);put(1,63,1);put(1,64,1)
  put(idx[:,0],65,3)
  for j in range(1,16):put(idx[:,j],64+4*j,4)
  result.append(np.stack([lo,hi],axis=1).astype('<u8').tobytes())
  expected.append((((64-weights[idx,None])*a[:,None,:]+weights[idx,None]*b[:,None,:]+32)>>6).astype(np.uint8))
 raw=b''.join(result); assert len(raw)==W*H
 (P/f'{name}.dds').write_bytes(dds_header(W,H)+raw)
 decoded=np.asarray(Image.open(P/f'{name}.dds').convert('RGB'))
 exp=np.concatenate(expected).reshape(H//4,W//4,4,4,3).transpose(0,2,1,3,4).reshape(H,W,3)
 assert np.array_equal(decoded,exp),f'BC7 verify failed {name}'
 mse=((decoded.astype(np.float32)-arr)**2).mean(); print(name,len(raw), 'BC7 verified, PSNR',10*math.log10(255**2/mse),flush=True)
 (P/f'{name}.bc7').write_bytes(raw)
encode(Image.fromarray(data.astronaut()).resize((W,H),Image.Resampling.LANCZOS),'photo_upscaled')
encode(Image.fromarray(data.brick()).convert('RGB').resize((W,H),Image.Resampling.LANCZOS),'brick_upscaled')
rng=np.random.default_rng(42); f=np.zeros((H,W),np.float32)
for scale,amp in [(16,36),(64,26),(256,16),(1024,10),(3840,4)]:
 h=max(2,round(scale*H/W)); n=rng.normal(0,1,(h,scale)).astype(np.float32); f+=np.asarray(Image.fromarray(n).resize((W,H),Image.Resampling.BILINEAR))*amp
rgb=np.stack([np.clip(f+112,0,255),np.clip(f*.9+100,0,255),np.clip(f*.75+83,0,255)],axis=2).astype(np.uint8)
encode(Image.fromarray(rgb),'terrain_procedural')
