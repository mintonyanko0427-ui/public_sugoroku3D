from pathlib import Path
import numpy as np,struct,sys
root=Path(__file__).resolve().parents[1]/'assets'
for name in (sys.argv[1:] or ['timber_hero','timber_thief','timber_tank','timber_mage','timber_tree','timber_tree_stump','timber_tree_upper']):
 p=root/(name+'.anm');magic,frames,count,duration=struct.unpack('<4sIIf',p.open('rb').read(16));assert magic==b'ANM1'
 src=np.memmap(p,mode='r',offset=16,dtype=np.dtype([('v','<f4',(9,)),('c','<u4')]),shape=(frames,count))
 keys=np.empty((count*3,frames*3),dtype=np.float32)
 for f in range(frames):keys[:,f*3:f*3+3]=src[f]['v'].reshape(-1,3)
 unique,indices,inverse=np.unique(keys,axis=0,return_index=True,return_inverse=True)
 for f in range(frames):assert np.array_equal(unique[inverse,f*3:f*3+3],src[f]['v'].reshape(-1,3))
 out=root/(name+'.ian')
 with out.open('wb') as stream:
  stream.write(struct.pack('<4sIIIf',b'IAN1',frames,len(unique),count,duration))
  tri=np.empty(count,dtype=np.dtype([('i','<u4',(3,)),('c','<u4')]));tri['i']=inverse.reshape(-1,3);tri['c']=src[0]['c'];stream.write(tri.tobytes())
  for f in range(frames):stream.write(unique[:,f*3:f*3+3].astype('<f4').tobytes())
 print(name,count,len(unique),p.stat().st_size,'->',out.stat().st_size,flush=True)
 del src,keys,unique,inverse,tri
