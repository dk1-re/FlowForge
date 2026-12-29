"""Mist Run replay checks on Win64. Requires NumPy and Pillow.
Frames and FP16 buffers stay next to this run's output. The small JSON report
contains the original invocation and metrics for the matching camera samples.
"""
from pathlib import Path as P
import argparse,json
import numpy as np
from Capture import arguments,run,digest
from CheckMistRun import report,metadata,field
from CheckEmission import audit

def save(path,obj):
    path.write_text(json.dumps(obj,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf-8')

def test(opts):
    root=opts.out.resolve()
    root.mkdir(parents=True,exist_ok=True)
    flags='-MistRun -Night -LampFog=3 -LampList=4 -ShadowPolicy=0 '
    def trial(name,extra='',**overrides):
        opts0=dict(mode=7,w=960,take=0,quality=1,start=-.51,step=96,warm=30,count=5,stride=60)
        args=arguments(**{**opts0,**overrides},extra=(flags+extra).strip())
        return run(opts.exe,root/name,args,api=opts.api)
    for scene,layer in [('Full',''),('NoWake',' -NoWake'),('NoBeam',' -LampNoFog'),('NoMist',' -NoMist')]:
        trial(scene,'-LampAudit'+layer)
    res=report(root)
    save(root/'Layers.json',res)
    emit={}
    for key,mode,n in [('Walk',6,456),('Run',7,250)]:
        trial(key,'-DuetAudit=60 -ForgeRecord',w=704,mode=mode,quality=0,start=0,step=n,count=1,stride=1)
        d=root/key
        emit[key]=dict(test=metadata(d),actors=audit(d),sha256={i:digest(d/i)for i in ['Duet.csv','Input.csv']})
        print(key,[(v['name'],v['steps'],v['stationaryMass'],v['meanImpact'],v['meanRaised'])for v in emit[key]['actors']])
    save(root/'Footfall.json',emit)

    # Body, camera and sun remain stationary. A live rig, a locked rig and
    # a live rig without local shadow maps share the same initial medium.
    # Hide the moving bulb meshes so the camera rays end on the same surfaces.
    checks={}
    for name,option in [('Moving',''),('Locked',' -LampFixed'),('Open',' -LampNoShadow'),('Still',' -NoWake')]:
        trial(name,'-LampAudit -LampHide -InkFreeze -ForgeRecord'+option,w=864,step=51,stride=37,count=4,start=1.15)
        inputs=(root/name/'Input.csv').read_text('utf-8-sig').splitlines()[1:]
        assert len(inputs)>0 and all(float(r.split(',')[9])==0 for r in inputs)
        checks[name]=dict(**metadata(root/name),zeroDensityInputs=len(inputs))
    def read(name,buffer,i):return field(root/name/f'Check-{i:05d}-{buffer}0.f16')
    def compare(a,b):
        d=np.abs(a[:,:,:3]-b[:,:,:3])
        return dict(mean=float(d.mean()),peak=float(d.max()),changed=int(np.count_nonzero(np.amax(d,axis=2)>.00025)))
    details=[]
    for i in range(4):
        a=read('Moving','Air',i)
        b=read('Moving','Opaque',i)
        row={}
        for key in ('Locked','Open','Still'):
            c=read(key,'Air',i); e=read(key,'Opaque',i)
            row[key]=dict(air=compare(a,c),opaque=compare(b,e),transmittance=float(np.max(np.abs(a[:,:,3]-c[:,:,3]))))
        details.append(row)
    measured={'method':checks,'frames':details}
    save(root/'Lamps.json',measured)
    print('frozen motion, source sweep, local shadows',[[r[k]['air']['changed']for k in ('Still','Locked','Open')] for r in details])
    # Verify the emitter stream above at full precision. The GPU dump is
    # binary16, so compare the optical output within the storage precision.
    assert all(r['Still']['air']['peak']<=.001 and r['Still']['air']['mean']<.000002
               and r['Still']['opaque']['peak']==0 for r in details)
    assert all(r[k]['transmittance']<=.0005 for r in details for k in ('Locked','Open','Still'))
    assert all(r['Locked']['air']['changed']>1000 for r in details)
    for k in ('Locked','Open'):
        assert max(r[k]['air']['changed']for r in details)>0
        assert max(r[k]['opaque']['changed']for r in details)>0
    print('PASS',res['configuration']['device'],res['configuration']['api'])
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--exe',type=P,default=P(__file__).resolve().parents[3]/'Win64/FlowForgeLab/Binaries/Win64/FlowForgeLab.exe')
    p.add_argument('--out',type=P,required=True)
    p.add_argument('--api',choices=['11','12'],default='11')
    test(p.parse_args())
