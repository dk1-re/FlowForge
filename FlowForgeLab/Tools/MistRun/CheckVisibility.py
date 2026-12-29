"""Read the offline slider's synchronized quadrants and report display-space differences over time.
The masks describe this compressed review clip, not physical radiance or isolated object coverage.
"""
from pathlib import Path as P
import json, argparse, subprocess, shutil, statistics
import numpy as np
from Capture import digest
from Film import read, save

W,H=640,360
def luma(rgb):
    # Approximate Rec.709 Y' on decoded R'G'B' in [0, 255].
    return (54*rgb[...,0]+183*rgb[...,1]+19*rgb[...,2]+128)//256

def measure(rgb):
    panels=[rgb[j*H+2:(j+1)*H-2,i*W+2:(i+1)*W-2].astype(np.int32) for j in range(2) for i in range(2)]
    full,quiet,dark,clear=panels
    hue=full[...,2]-full[...,0]
    change=hue-(quiet[...,2]-quiet[...,0])
    y=luma(full)
    return dict(cyan=int(np.count_nonzero((change>28)&(hue>28))),
                orange=int(np.count_nonzero((change< -28)&(hue< -28))),
                scatter=int(np.count_nonzero((y-luma(dark))>16)),
                fog=int(np.count_nonzero(np.abs(y-luma(clear))>16)))

def analyze(folder,tool):
    manifest=read(folder/'Layers.json')
    video=folder/manifest['film']
    assert digest(video)==manifest['sha256']
    assert [t['name'] for t in manifest['takes']]==['Full','NoWake','NoBeam','NoMist']
    size=W*H*4*3
    command=[tool,'-v','error','-xerror','-nostdin','-threads','2','-i',str(video),
             '-an','-vf',f'scale={2*W}:{2*H}:flags=area,format=rgb24','-f','rawvideo','pipe:1']
    rows=[]
    with subprocess.Popen(command,stdout=subprocess.PIPE,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as p:
        while data:=p.stdout.read(size):
            assert len(data)==size
            a=np.frombuffer(data,dtype=np.uint8).reshape(2*H,2*W,3)
            rows.append(measure(a))
    assert p.returncode==0
    assert len(rows)==manifest['frameCount'] and rows
    pixels=(W-4)*(H-4)
    together=sum(all(r[k]>=pixels*.001 for k in ('cyan','orange')) for r in rows)
    stats={}
    for k in rows[0]:
        counts=[r[k] for r in rows]
        stats[k]=dict(min=min(counts),median=statistics.median(counts),max=max(counts),
                      medianPercent=round(100*statistics.median(counts)/pixels,3),minimumAt=counts.index(min(counts)))
    report=dict(sha256=manifest['sha256'],frames=len(rows),fps=manifest['fps'],panel=[W,H],border=2,
                pixels=pixels,bothColorsAboveOnePerMille=together,counts=stats,perFrame=rows)
    save(folder/'Visibility.json',report)
    print('Frames with both colors at >= 0.1% each',together,'/',len(rows),stats)
    return report

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',type=P,default=P(__file__).resolve().parents[3]/'Review')
    parser.add_argument('--encoder',default=shutil.which('ffmpeg') or 'ffmpeg')
    a=parser.parse_args()
    analyze(a.out,a.encoder)
