"""Capture and assemble Mist Run directly from its Win64 program.

Use --out to select a fresh folder. The cue sheet contains exact starts,
simulation steps, lens IDs and output frame counts. No screen capture,
motion interpolation or fitted colour corrections are used.
"""
from pathlib import Path as P
import argparse,json,subprocess,struct,os,re,shutil
from Capture import arguments,run,digest

def read(p):return json.loads(p.read_bytes())
def save(p,v):p.write_text(json.dumps(v,indent=2,ensure_ascii=False,allow_nan=False)+'\n',encoding='utf-8')
def invoke(cmd,log):
    with log.open('wb') as out:
        res=subprocess.run([str(x)for x in cmd],stdin=subprocess.DEVNULL,stdout=out,stderr=subprocess.STDOUT,
                           creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
    if res.returncode:raise RuntimeError(log.read_text('utf-8',errors='replace')[-1800:])
def inspect(root,key,n,w,h):
    f=root/key
    spec=read(f/'spec.json')
    count=spec['images']
    assert count==n and (f/'complete.txt').exists(),key
    log=(f/'Game.log').read_text('utf-8-sig',errors='replace')
    assert 'FLOW_DONE success' in log and 'FF_WAKE lattice=' in log and 'FF_RIG' in log
    state=re.findall(r'FF_END steps=(\d+) dropped_s=([.0-9]+) dropped_inputs=(\d+)',log)
    assert state and float(state[-1][1])<1e-4 and int(state[-1][2])==0
    names=list(f.glob('Frame-*.png'))
    assert len(names)==count,f
    for i in range(count):
        file=f/f'Frame-{i:05}.png'
        with file.open('rb') as fd:head=fd.read(24)
        assert head.startswith(b'\x89PNG') and struct.unpack('>II',head[16:24])==(w,h),file
    assert digest(f/'Frame-00000.png')==spec['first']
    assert digest(f/f'Frame-{count-1:05d}.png')==spec['last']
    if count>1:assert spec['first']!=spec['last']
    return spec

def setup(cues,name):
    shot={**cues['default'],**cues['shots'][name]}
    key=shot.pop('variant',None)
    if key:shot['extra']+=' '+cues['variants'][key]
    return shot

def film_source(w,h):
    return f'scale={w}:{h}:flags=lanczos+accurate_rnd:in_range=pc:out_range=tv:out_color_matrix=bt709,format=yuv420p,setsar=1'
def encode(cues,opts,title):
    job=cues['films'][title]
    w,h=job['size']
    fps=job['fps']
    root=opts.out
    final=root/(title+'.mp4')
    if final.exists() and not opts.replace:raise FileExistsError(final)
    cmd=[opts.encoder,'-loglevel','warning','-hide_banner','-nostdin','-y','-filter_complex_threads','4']
    graph=[];ids=[];inputs=[]
    frames=0
    grid=job.get('quad',False)
    for i,cut in enumerate(job['cuts']):
        name=cut[0]
        s=setup(cues,name)
        assert fps*s.get('stride',1)==s['rate']
        offset=cut[1] if len(cut)>1 else 0
        count=cut[2] if len(cut)>2 else s['count']-offset
        assert 0<=offset<s['count'] and 0<count<=s['count']-offset
        spec=inspect(root,name,s['count'],s['w'],s.get('h',s['w']*9//16))
        inputs.append({'name':name,'offset':offset,'frames':count,'render':spec})
        cmd+=['-threads','2','-framerate',fps,'-start_number',offset,'-i',root/name/'Frame-%05d.png']
        tag=f'[v{i}]'
        graph.append(f'[{i}:v]trim=end_frame={count},setpts=PTS-STARTPTS,'+film_source(w,h)+tag)
        ids.append(tag)
        if grid:
            if i>0:assert frames==count
            frames=count
        else:frames+=count
    if grid:
        assert len(ids)==4
        graph.append(''.join(ids)+'xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0:shortest=1[assembled]')
        w*=2;h*=2
    else:graph.append(''.join(ids)+f'concat=n={len(ids)}:v=1:a=0[assembled]')
    cmd+=['-filter_complex',';'.join(graph),'-map','[assembled]','-an','-frames:v',frames,
          '-c:v','libx264','-preset',job.get('preset','medium'),'-threads','6','-crf',job.get('crf',15),
          '-pix_fmt','yuv420p','-r',fps,'-g',fps,'-bf','3','-color_primaries','bt709','-color_trc','bt709',
          '-colorspace','bt709','-movflags','+faststart','-metadata','title=FlowForge | '+title,final]
    print('Encoding',title,frames,'frames',flush=True)
    invoke(cmd,root/(title+'.encode.log'))
    # Decode the entire film and require every frame to be present once.
    report=root/(title+'.decode.log')
    invoke([opts.encoder,'-v','error','-xerror','-nostdin','-progress','pipe:1','-i',final,'-f','null','-'],report)
    entries=report.read_text('utf-8')
    assert 'progress=end' in entries
    last=lambda label:int(re.findall('^'+label+r'=(\d+)',entries,re.M)[-1])
    assert last('frame')==frames
    assert last('dup_frames')==last('drop_frames')==0
    result={'film':final.name,'size':[w,h],'frameCount':frames,'fps':fps,'duration':frames/fps,
        'sha256':digest(final),'takes':inputs}
    save(root/(title+'.json'),result)
    print(title,result['duration'],'s',result['sha256'],flush=True)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('action',choices=['render','encode','all','inspect'])
    p.add_argument('--cues',type=P,default=P(__file__).with_name('Shots.json'))
    p.add_argument('--exe',type=P)
    p.add_argument('--api',choices=['11','12'],default='11')
    p.add_argument('--out',type=P,required=True)
    p.add_argument('--encoder',default=shutil.which('ffmpeg') or 'ffmpeg')
    p.add_argument('--select',default='.*')
    p.add_argument('--replace',action='store_true',help='replace only the selected assembled movies')
    opts=p.parse_args()
    cues=read(opts.cues)
    root=opts.out.resolve()
    root.mkdir(exist_ok=True,parents=True)
    if opts.action in ['render','all','inspect']:
        for name in cues['shots']:
            if not re.fullmatch(opts.select,name):continue
            s=setup(cues,name)
            if opts.action!='inspect':
                assert opts.exe and opts.exe.exists()
                run(opts.exe,root/name,arguments(**s),api=opts.api)
            info=inspect(root,name,s['count'],s['w'],s.get('h',s['w']*9//16))
            print(name,'verified',info['images'],info['rhi'],flush=True)
    if opts.action in ['encode','all']:
        for title in cues['films']:
            if opts.action=='encode' and not re.fullmatch(opts.select,title):continue
            encode(cues,opts,title)
if __name__=='__main__':main()
