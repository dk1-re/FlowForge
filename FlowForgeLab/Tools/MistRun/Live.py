"""Measure the actual interactive game loop with the options in a distributed launcher.
No fixed update override, test scene, PNG readback or timing limit on the frame rate.
Use Python 3.10+ and a Development package of the included UE project.
"""
from pathlib import Path as P
import argparse,csv,math,json,re,time,statistics as st,subprocess
from Capture import digest
from Perf import stats

def launch_options(cmd,api):
    line=next(s for s in cmd.read_text('ascii').splitlines() if s.startswith('start ') and '"%GAME%" ' in s)
    flags=line.split('"%GAME%" ')[1].replace('%API%','-d3d12 -sm5' if api=='12' else '-d3d11').split()
    assert not any(x.startswith(('-FlowRecord','-FlowWarm','-FlowBench','-LampAudit','-FlowStart')) for x in flags)
    assert '-MistRun' in flags
    return flags

def capture(exe,output,cmd,api,n):
    exe=exe.resolve(strict=True)
    switches=launch_options(cmd,api)
    flags=[*switches,'-RenderOffscreen','-unattended','-stdout','-FullStdOutLogOutput','-NoVSync',
           '-ForgeProfile','-ExecCmds=CsvProfile FRAMES='+str(n),'-ExitAfterCsvProfiling','-Seconds=300','-csvCompression=0']
    d=output.resolve()
    d.mkdir(exist_ok=True,parents=True)
    lf=d/'Game.log'
    spec=d/'spec.json'
    stamp=dict(program=digest(exe),index=digest(exe.parents[2]/'Content/Paks/FlowForgeLab-Windows.utoc'),
               launcher=cmd.name,command=digest(cmd),frames=n,flags=flags)
    if spec.exists():
        previous=json.loads(spec.read_bytes())
        assert previous['input']==stamp,d
        assert digest(d/previous['file'])==previous['csv'] and digest(lf)==previous['log']
        return previous
    assert not any(d.iterdir()),'Use an empty output directory'
    args=[str(exe),*flags,'-abslog='+str(lf),'-UserDir='+str(d/'Local')]
    with (d/'stdout.txt').open('wb') as out:
        t=time.perf_counter()
        result=subprocess.run(args,stdout=out,stderr=subprocess.STDOUT,cwd=exe.parent,timeout=380,
            creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
        duration=time.perf_counter()-t
    assert result.returncode==0,(d,result.returncode)
    if not lf.exists():
        logs=list((d/'Local').rglob('Game.log'))
        assert len(logs)==1
        lf.write_bytes(logs[0].read_bytes())
    log=lf.read_text('utf-8-sig',errors='replace')
    assert not any(x in log for x in ('Ensure condition failed','Fatal error:',': Error:','GPU crashed',
        'Assertion failed','Unhandled Exception','FF_FRAME,','FLOW_DONE','Failed to compile Material')),lf
    assert all(x in log for x in ('FLOW_START','record=0 start=0 stride=1','FF_RIG','FF_WAKE lattice=',
        'Capture Starting','Capture Ended.','CsvProfiler.ExitAfterCsvProfiling',
        'RHI D3D'+api+' with Feature Level SM5 is supported and will be used.','shaderplatform="PCD3D_SM5"')),lf
    profile,=[p for p in (d/'Local').rglob('Profile*.csv') if p.parent.name=='CSV']
    with profile.open(encoding='utf-8-sig',newline='')as f:rows=list(csv.reader(f))
    i=rows[0].index('FrameTime')
    assert len(rows) in (n+3,n+4) and rows[-2].index('FrameTime')==i and rows[-1][0]=='[HasHeaderRowAtEnd]'
    all_times=[float(row[i]) for row in rows[1:n+1]]
    assert all(math.isfinite(v) and v>0 for v in all_times[1:])
    skip=min(100,n//4)
    ms=all_times[skip:]
    summary=stats(ms)
    summary['fps']=round(1000/st.fmean(ms),2)
    summary['p99']=round(sorted(ms)[math.ceil(len(ms)*.99)-1],3)
    requested=[int(next(x.split('=')[1]for x in flags if x.startswith(z))) for z in ('-ResX=','-ResY=')]
    actual=list(map(int,re.search(r'FF_VIEW [^\n]*?rect=(\d+)x(\d+)',log).groups()))
    assert requested==actual,('UE clamped the requested window',requested,actual)
    doc=dict(input=stamp,api='D3D'+api,shader='SM5',
        gpu=re.search(r'LogRHI:\s+Name:\s*([^\r\n]+)',log)[1].strip(),
        driver=re.search(r'LogRHI:\s+Driver Version:\s*([.\d]+)',log)[1],
        dimensions=actual,
        volume=re.search(r'FF_WAKE lattice=(\S+)',log)[1],seconds=round(duration,3),
        log=digest(lf),csv=digest(profile),file=profile.relative_to(d).as_posix(),
        skipFrames=skip,summary=summary,allFrameTimesMS=all_times)
    spec.write_text(json.dumps(doc,indent=2,allow_nan=False)+'\n','utf-8')
    return doc

def main():
    parser=argparse.ArgumentParser()
    default=P(__file__).resolve().parents[3]
    parser.add_argument('--dir',type=P,default=default)
    parser.add_argument('--exe',type=P)
    parser.add_argument('--out',type=P,required=True)
    parser.add_argument('--names',nargs='+',default=['Start','Economy','Quality'])
    parser.add_argument('--api',choices=['11','12'],default='11')
    parser.add_argument('--frames',type=int,default=360)
    opts=parser.parse_args()
    assert opts.frames>=120
    for key in opts.names:
        assert re.fullmatch('[A-Za-z0-9]+',key)
        info=capture(opts.exe or opts.dir/'Win64/FlowForgeLab/Binaries/Win64/FlowForgeLab.exe',
           opts.out/key,opts.dir/(key+'.cmd'),opts.api,opts.frames)
        print(key,info['gpu'],info['dimensions'],info['summary'],flush=True)
if __name__=='__main__':main()
