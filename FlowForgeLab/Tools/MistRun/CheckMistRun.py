"""Inspect genuine UE output from the four matching camera passes.
Python 3.10+, NumPy, Pillow. The input PNGs are read only."""
from pathlib import Path
import argparse,hashlib,json,re
from statistics import mean
import numpy as np
from PIL import Image

def digest(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda:f.read(1<<20),b''):h.update(block)
    return h.hexdigest()
def field(p):
    with p.open('rb') as f:
        w,h,c,b=np.fromfile(f,dtype='<i4',count=4)
        assert c==4 and b==16 and 0<w<=16384 and 0<h<=16384,p
        data=np.fromfile(f,dtype='<f2').astype(np.float32).reshape(h,w,4)
    assert np.isfinite(data).all(),p
    return data
def png(p):
    with Image.open(p) as image:return np.asarray(image,dtype=np.int16)[:,:,:3]
def metadata(folder):
    spec=json.loads((folder/'spec.json').read_bytes())
    log=(folder/'Game.log').read_text('utf-8-sig',errors='replace')
    assert 'FLOW_DONE success' in log and 'FF_WAKE lattice=' in log and 'FF_RIG' in log
    assert not any(m in log for m in [': Error:','Ensure condition failed','Fatal error:','Unhandled Exception'])
    end=re.findall(r'FF_END steps=(\d+) dropped_s=([0-9.]+) dropped_inputs=(\d+)',log)
    assert end and float(end[-1][1])<.0001 and int(end[-1][2])==0, (folder,end)
    parts=re.findall(r'FF_WAKE lattice=(\d+x\d+x\d+) correction=(\d+)',log)
    assert len(set(parts))==1
    return dict(binary=spec['input']['exe'],api=spec['rhi'],device=spec['adapter'],shader=spec['shader'],
                lattice=parts[-1][0],corrected=bool(int(parts[-1][1])),steps=int(end[-1][0]),images=spec['images'],
                arguments=spec['input']['args'])
def clipped_mean(a):
    return round(float(np.mean(a)),6)
def footprint(full,base):
    # Isolate net contribution relative to exactly the same simulation with
    # emission and extinction disabled for the two dyes only.
    delta=full-base
    r,g,b=np.moveaxis(delta,2,0)
    cold=(b>18)&(b-r>30)&(g-r>10)
    warm=(r>18)&(r-b>30)&(r-g>12)
    result={}
    for name,mask in [('ice',cold),('ember',warm)]:
        y,x=np.where(mask)
        result[name]=dict(pixels=len(x),fraction=clipped_mean(mask))
        if len(x):
            result[name]['centerUV']=[round(float(x.mean()/mask.shape[1]),4),round(float(y.mean()/mask.shape[0]),4)]
            result[name]['height90']=round(float((np.percentile(y,95)-np.percentile(y,5))/mask.shape[0]),4)
    return result
def review(folder):
    variants=['Full','NoWake','NoMist','NoBeam']
    desc={v:metadata(folder/v) for v in variants}
    def context(config):
        return {**config,'arguments':[a for a in config['arguments'] if a not in ('-NoWake','-NoMist','-LampNoFog')]}
    configs=[context(v)for v in desc.values()]
    assert all(c==configs[0] for c in configs)
    config=configs[0]
    assert '-LampAudit' in config['arguments']
    assert config['images']>0
    expected={'Full':set(),'NoWake':{'-NoWake'},'NoMist':{'-NoMist'},'NoBeam':{'-LampNoFog'}}
    for k,v in desc.items():
        assert set(v['arguments'])-set(config['arguments'])==expected[k]
    summary=[]
    for i in range(config['images']):
        label=f'{i:05d}'
        name=f'Frame-{label}.png'
        air=f'Check-{label}-Air0.f16'
        opaque=f'Check-{label}-Opaque0.f16'
        frames={k:png(folder/k/name)for k in variants}
        full=frames['Full']
        diffs={}
        a=field(folder/'Full'/air)
        t=a[:,:,3]
        assert 0<=t.min() and t.max()<=1
        ref=field(folder/'Full'/opaque)
        for k in variants[1:]:
            b=field(folder/k/air)
            diff=np.abs(full-frames[k])
            od=np.abs(ref-field(folder/k/opaque))
            dt=np.abs(a[:,:,3]-b[:,:,3])
            diffs[k]=dict(changed=clipped_mean(np.max(diff,axis=2)>8),rgb8=clipped_mean(diff),
                airLinear=clipped_mean(abs(a[:,:,:3]-b[:,:,:3])),opaqueLinear=clipped_mean(od),
                maxOpaque=round(float(od.max()),6),transmissionDelta=clipped_mean(dt))
        summary.append(dict(index=i,hashes={k:digest(folder/k/name) for k in variants},
            difference=diffs,transmissionPercentiles=[round(float(x),4)for x in np.percentile(t,[5,50,95])],
            wake=footprint(full,frames['NoWake'])))
    for row in summary:
        assert all(v['maxOpaque']==0 for v in row['difference'].values()),'opaque pass changed'
        assert row['difference']['NoBeam']['transmissionDelta']<.0001
        assert row['difference']['NoMist']['transmissionDelta']>.01
    assert all(max(f['difference'][k]['changed']for f in summary)>.01 for k in ('NoWake','NoMist','NoBeam'))
    assert all(max(f['wake'][k]['fraction'] for f in summary)>.004 for k in ('ice','ember'))
    return dict(configuration=config,variants={k:v['arguments'] for k,v in desc.items()},frames=summary)
def report(folder):
    r=review(folder)
    print({k:v for k,v in r['configuration'].items() if k not in ['arguments','binary']})
    for f in r['frames']:
        print(f['index'],f['transmissionPercentiles'],[int(w['pixels'])for w in f['wake'].values()],
            [(v['changed'],v['maxOpaque'],v['transmissionDelta'])for v in f['difference'].values()])
    return r
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path);p.add_argument('--report',type=Path)
    args=p.parse_args();res=report(args.folder)
    if args.report:args.report.write_text(json.dumps(res,indent=2,ensure_ascii=False,allow_nan=False)+'\n','utf-8')
