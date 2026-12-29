"""Summarise fixed-step UE tests from the game log. No capture or GPU readback during timing."""
import json,re,statistics,math,sys
from pathlib import Path as P
def percentile(data,f):
    vals=sorted(data);at=(len(vals)-1)*f;i=int(at)
    return vals[i]+(at-i)*(vals[min(i+1,len(vals)-1)]-vals[i])
def stats(samples):
    return dict(ms=round(statistics.fmean(samples),4),p50=round(percentile(samples,.5),4),
        p95=round(percentile(samples,.95),4),samples=len(samples))
def summarize(folder):
    s=json.loads((folder/'spec.json').read_bytes())
    args=s['input']['args']
    def num(name,default=0):
        return next((int(a.split('=')[1])for a in args if a.startswith('-'+name+'=')),default)
    start,n=num('FlowStart'),num('FlowBench')
    assert not any(f.startswith(('-FlowRecord=','-ForgeDump=','-InkProbe','-LampAudit'))for f in args)
    assert start>0 and n>0 and s['images']==0
    log=(folder/'Game.log').read_text('utf-8-sig',errors='replace')
    assert re.search('FF_END .*dropped_s=0[.]0+ dropped_inputs=0',log) and 'FLOW_DONE success' in log
    buf={}
    for label in ['FF_FRAME','FF_GPU']:
        data=[list(map(float,m.split(',')))for m in re.findall(label+',([0-9.,]+)',log)]
        step=0 if label=='FF_FRAME' else 1
        data=[row for row in data if start<=row[step]<start+n]
        buf[label]=data
    assert [r[0]for r in buf['FF_FRAME']]==list(range(start,start+n))
    wall=[r[4]*.001 for r in buf['FF_FRAME']]
    frame=stats(wall)
    frame['fps']=round(1000/statistics.mean(wall),2)
    frame['under33ms']=round(sum(x<=1000/30 for x in wall)/len(wall),4)
    result={'name':folder.name,'device':s['adapter'],'driver':s['driver'],'api':s['rhi'],'shader':s['shader'],
            'size':[num('ResX'),num('ResY')],'skip':start,'frames':n,'frame':frame,
            'binary':s['input']['exe'],'args':args}
    if buf['FF_GPU']:
        assert all(len(r)==16 and all(x>=0 for x in r[7:]) for r in buf['FF_GPU'])
        cols=['wind','inject','projection','dyeAndWake','lightGrid','scatter','history','resolve','total']
        result['mistGPU']={name:stats([r[i]*.001 for r in buf['FF_GPU']])for i,name in enumerate(cols,7)}
    return result
if __name__=='__main__':
    folder=P(sys.argv[1])
    report=[summarize(f.parent) for f in sorted(folder.glob('*/spec.json'))]
    assert report
    for s in report:
        print(s['name'],s['frame'],'mist ms',s.get('mistGPU',{}).get('total',{}).get('ms'))
    (folder/'Performance.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n','utf-8')
