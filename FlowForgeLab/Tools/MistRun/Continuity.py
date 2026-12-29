"""Check the decoded movies against the Unreal lens log. No frame rewriting."""
from pathlib import Path as P
from Capture import digest
from Film import read,save,setup
import numpy as np
import argparse,re,json,subprocess,shutil
def analyze(folder,cues,title,encoder):
    file=folder/f'{title}.mp4'
    info=read(folder/f'{title}.json')
    assert info['sha256']==digest(file)
    config=cues['films'][title]
    assert len(config['cuts'])==1 and len(info['takes'])==1
    take=info['takes'][0]
    key=take['name']; parameters=setup(cues,key)
    d=folder/key
    names=sorted(d.glob('Frame-*.png'))
    assert len(names)==take['frames']==info['frameCount']
    shots=re.findall(r'FF_RUN_LENS frame=(\d+) time=([0-9.]+) take=(\d+) lens=(\d+)',
        (d/'Game.log').read_text('utf-8-sig',errors='replace'))
    start=parameters['step']+take['offset']
    fps=info['fps']
    lenses=[]
    for frametime,seconds,camera,lens in shots:
        assert int(camera)==parameters['take']
        i=int(frametime)-start
        if i>=len(names):break
        if i<=0:lenses.clear()
        lenses.append(dict(atFrame=max(0,i),seconds=round(max(0,i)/fps,5),lens=int(lens)))
    assert lenses and lenses[0]['atFrame']==0
    if parameters['take']==28:assert {0,21,22,23,24,25,26,27}.issubset({s['lens']for s in lenses})
    else:assert len(lenses)==1
    # Read luma for every output frame. The proxy is a measurement, not
    # an asset. Keep scene cuts separate from within-shot motion.
    sample=subprocess.run([str(encoder),'-nostdin','-v','error','-xerror','-threads','4','-i',str(file),'-an',
        '-vf','scale=192:108:flags=area,format=gray','-pix_fmt','gray','-f','rawvideo','pipe:1'],
        stdout=subprocess.PIPE,check=True,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    raw=np.frombuffer(sample.stdout,np.uint8).reshape(-1,192*108)
    assert len(raw)==info['frameCount']
    means=raw.mean(axis=1)
    assert 5.<float(means.min()) and float(means.max())<250.
    deltas=np.array([float(np.mean(np.abs(np.subtract(raw[i],raw[i-1],dtype=np.int16))))for i in range(1,len(raw))])
    cuts=[x['atFrame']for x in lenses[1:]]
    skip=set(cuts)
    motion=np.asarray([v for i,v in enumerate(deltas,1)if i not in skip])
    assert motion.min()>0.,'Duplicate frame detected'
    hot=sorted([(round(float(v),4),i) for i,v in enumerate(deltas,1)if i not in skip],reverse=True)[:10]
    summary=dict(filename=file.name,frames=len(raw),fps=fps,sourceWidth=parameters['w'],
        lensTimeline=lenses,cutDeltas=[round(float(deltas[k-1]),4)for k in cuts],
        lumaRange=[float(means.min()),float(means.max())],
        withinShotLumaMADPercentiles={str(x):float(np.percentile(motion,x))for x in (0,10,50,90,95,99,100)},
        largestChanges=hot,duplicates=int(np.count_nonzero(deltas==0)))
    print(title,'changes/255',len(cuts),'cuts','peaks',hot[:4],'cut deltas',summary['cutDeltas'])
    save(folder/(title+'.continuity.json'),summary)
    return summary
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--out',type=P,required=True)
    p.add_argument('--cues',type=P,default=P(__file__).with_name('Shots.json'))
    p.add_argument('--encoder',default=shutil.which('ffmpeg') or 'ffmpeg')
    p.add_argument('--select',default='.*')
    opts=p.parse_args()
    cues=read(opts.cues)
    for title,v in cues['films'].items():
        if not v.get('quad') and re.fullmatch(opts.select,title):
            analyze(opts.out,cues,title,opts.encoder)
