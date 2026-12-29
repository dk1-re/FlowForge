"""Shared Win64 test runner. Verifies the selected adapter, RHI and shader platform."""
from pathlib import Path
import argparse
import json
import subprocess
import re
import os
import time
import hashlib

def digest(path):
    h=hashlib.sha256()
    with path.open("rb") as fh:
        while buf:=fh.read(1<<20):h.update(buf)
    return h.hexdigest()

def run(exe,folder,options,repeat=False,api="11"):
    exe=Path(exe).resolve(strict=True)
    folder=Path(folder).resolve()
    folder.mkdir(parents=True,exist_ok=True)
    meta=folder/'spec.json'
    platform={'11':['-d3d11'],'12':['-d3d12','-sm5'],'6':['-d3d12','-sm6']}[str(api)]
    if any(p.lower() in ['-d3d11','-d3d12','-sm5','-sm6','-warp'] for p in options):raise ValueError('Use the api parameter')
    args=['-windowed','-RenderOffscreen','-NoVSync','-ForceRes','-NoScreenMessages',*platform,
        '-notraceserver','-NoSplash','-NoLoadingScreen','-unattended','-NoSound','-NoAnalytics','-NoHMD',
        '-stdout','-FullStdOutLogOutput',*options]
    if '/Game/Terminal/NightLine' in args:
        args.remove('/Game/Terminal/NightLine')
        args.insert(0,'/Game/Terminal/NightLine')
    if any(s.startswith('-FlowBench=') for s in args) and any(
        s.startswith(('-ForgeDump=', '-LampAudit', '-FlowRecord=', '-InkProbe', '-rdoc')) for s in args):
        raise ValueError('no captures, synchronous dumps or probes during timed trials')
    stamp={'exe':digest(exe),'index':digest(exe.parents[2]/'Content/Paks'/(exe.stem+'-Windows.utoc')),
           'args':args}
    if meta.is_file():
        doc=json.loads(meta.read_bytes())
        if doc['input']!=stamp:raise FileExistsError("Different configuration or binary: "+str(folder))
        if not repeat:
            if not (folder/'complete.txt').is_file():raise FileNotFoundError(folder/'complete.txt')
            if doc['images']:
                assert len(list(folder.glob('Frame-*.png')))==doc['images']
                assert digest(folder/'Frame-00000.png')==doc['first']
                assert digest(folder/('Frame-%05d.png'%(doc['images']-1)))==doc['last']
            return doc
        raise FileExistsError(folder)
    if any(folder.iterdir()):raise FileExistsError(folder)
    t=time.monotonic()
    with (folder/'stdout.txt').open('wb') as out:
        result=subprocess.run([str(exe),*args,'-FlowOut='+str(folder),'-abslog='+str(folder/'Game.log')],
            cwd=exe.parent,stdout=out,stderr=subprocess.STDOUT,timeout=5400,
            creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    log=(folder/'Game.log').read_text('utf-8-sig',errors='replace')
    if result.returncode or 'FLOW_DONE success' not in log or not (folder/'complete.txt').exists() or any(s in log for s in (
        ': Error:','Ensure condition failed','Fatal error:','Failed to compile Material',
        'Assertion failed','Unhandled Exception','GPU crashed','Overflow detected')):
        raise RuntimeError(str(folder)+' failed: see Game.log')
    expected='D3D11' if str(api)=='11' else 'D3D12'
    sm='SM6' if str(api)=='6' else 'SM5'
    if f'RHI {expected} with Feature Level {sm} is supported and will be used.' not in log or f'shaderplatform="PCD3D_{sm}"' not in log:
        raise ValueError(str(folder)+' log does not confirm RHI and shader target')
    gpu=re.search(r'LogRHI:\s+Name:\s*([^\r\n]+)',log)
    drv=re.search(r'LogRHI:\s+Driver Version:\s*([.\d]+)',log)
    if not gpu or 'Basic Render' in gpu[1]:raise ValueError('Hardware adapter missing')
    num=lambda key,default=0:next((int(x.split('=')[1]) for x in args if x.startswith('-'+key+'=')),default)
    count=num('FlowRecord')
    if len(list(folder.glob('Frame-*.png')))!=count:raise ValueError(str(folder)+' image count')
    if '-InkProbe' in args and len(list(folder.glob('Mask-*.bin')))!=count:raise ValueError(str(folder)+' mask count')
    if count and count!=sum((folder/f'Frame-{i:05}.png').is_file() for i in range(count)):raise ValueError('frame IDs')
    if num('FlowBench') and (count or '-InkProbe' in args or '-rdoc' in args):raise ValueError('timing and capture must be separate')
    res={'input':stamp,'seconds':round(time.monotonic()-t,3),'images':count,
         'adapter':gpu[1].strip(),'driver':drv[1] if drv else None,'rhi':expected,'shader':sm}
    if count and '-LampAudit' in args:
        views=2 if '-ForgeSplit' in args else 1
        families=['Opaque']
        if num('ForgePath')==3:families.append('Air')
        for target in families:
            if not all((folder/f'Check-{i:05}-{target}{v}.f16').is_file() for i in range(count) for v in range(views)):
                raise ValueError(f"missing {target} output in {folder}")
    if count:
        res['first']=digest(folder/'Frame-00000.png')
        res['last']=digest(folder/f'Frame-{count-1:05}.png')
    meta.write_text(json.dumps(res,indent=2)+'\n',encoding='utf-8')
    print(folder.name,res['seconds'],'s',flush=True)
    return res

def arguments(*,w=1280,h=None,mode=6,take=0,aa=1,quality=1,fog=3,start=0,step=45,count=3,stride=1,
              bench=0,warm=36,extra='',rate=60,clean=True):
    opts=[f'-ResX={w}',f'-ResY={h or w*9//16}',f'-FlowMode={mode}',f'-ForgeAA={aa}',
          f'-ForgeTake={take}',f'-ForgePath={fog}',f'-ForgeQuality={quality}',f'-FlowWarm={warm}',
          f'-DuetStart={start}',f'-FlowStart={step}',f'-FlowRate={rate}']
    if clean:opts.append('-FlowClean')
    if bench:opts+=[f'-FlowBench={bench}']
    else:opts+=[f'-FlowRecord={count}',f'-FlowStride={stride}']
    return opts+extra.split()
