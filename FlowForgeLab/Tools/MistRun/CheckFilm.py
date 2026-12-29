"""Read decoded RGB samples and check that each section of the player matches its frame source."""
from pathlib import Path as P
import subprocess,numpy as np,argparse,json,shutil
from Film import read,save
from Capture import digest
def decode(tool,file,size,t=None):
    params=[tool,'-v','error','-xerror','-nostdin','-threads','2']
    if t is not None:params+=['-ss',f'{t:.9f}']
    w,h=size
    params+=['-i',str(file),'-frames:v','1','-an','-vf',f'scale={w}:{h}:flags=area,format=rgb24','-pix_fmt','rgb24','-f','rawvideo','pipe:1']
    r=subprocess.run(params,check=True,stdout=subprocess.PIPE,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    return np.frombuffer(r.stdout,np.uint8).reshape(h,w,3).astype(np.int16)
def test(opts,key):
    root=opts.out
    info=read(root/(key+'.json'))
    film=root/info['film']
    assert info['sha256']==digest(film)
    mosaic=len(info['takes'])==4
    if mosaic:assert [r['name']for r in info['takes']]==['Full','NoWake','NoBeam','NoMist']
    w,h=320,180
    results=[]
    for i in [0,info['frameCount']//7,info['frameCount']//2,info['frameCount']*3//4,info['frameCount']-1]:
        out=decode(opts.encoder,film,(w*2,h*2)if mosaic else (w,h),i/info['fps'])
        row=dict(index=i,deltaRGB={})
        for j,shot in enumerate(info['takes']):
            name=shot['name']
            png=root/name/f"Frame-{i+shot['offset']:05d}.png"
            original=decode(opts.encoder,png,(w,h))
            a,b=j%2*w,j//2*h
            dist=np.abs(original-out[b:b+h,a:a+w,:])
            row['deltaRGB'][name]=float(dist.mean())
            assert dist.mean()<5.,(key,i,name,dist.mean())
        results.append(row)
    save(root/(key+'.samples.json'),dict(sampleWidth=w,sampleHeight=h,samples=results))
    print(key,'verified',len(results)*len(info['takes']),'frame samples, max RGB MAE',round(max(max(s['deltaRGB'].values())for s in results),3))
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--out',type=P,required=True)
    p.add_argument('--encoder',default=shutil.which('ffmpeg') or 'ffmpeg')
    p.add_argument('--names',nargs='+',default=['Showcase','Run','Layers'])
    opts=p.parse_args()
    for movie in opts.names:test(opts,movie)
