"""Cross-check the actual recorded wake inputs against the evaluated joint/pace log."""
from pathlib import Path as P
from collections import defaultdict
import csv,math,statistics,sys,json
def audit(folder):
    args=json.loads((folder/'spec.json').read_bytes())['input']['args']
    def number(name,default):
        return next((float(a.split('=',1)[1])for a in args if a.startswith('-'+name+'=')),default)
    assert number('DuetAudit',0)==60 and number('DuetStart',0)==0 and number('FlowRate',0)==60
    source=number('WakeSource',.88)
    with (folder/'Duet.csv').open(encoding='utf-8-sig')as f:
        poses={(int(r['frame']),int(r['role'])):r for r in csv.DictReader(f)}
    by=defaultdict(dict)
    with (folder/'Input.csv').open(encoding='utf-8-sig')as f:
        for row in csv.reader(f):
            if not row or not row[0].isdigit(): continue
            assert len(row)==14
            step=int(row[0]);idx=int(row[-1])
            assert idx not in by[step]
            by[step][idx]=list(map(float,row))
    assert len(by)>0
    assert sorted(by)==list(range(len(by)))
    results=[]
    for k,name in enumerate(['Ellen','Astra']):
        data=defaultdict(list)
        for i,inputs in by.items():
            assert len(inputs)==12
            rows=[inputs[11+k*271+47*j] for j in range(6)]
            pose=poses[i,k]
            yaw=math.radians(float(pose['yaw']))
            x,y=float(pose['x']),float(pose['y'])
            speed=float(pose['v'])
            tx,ty=math.cos(yaw),math.sin(yaw)
            data['error'].append(math.hypot(rows[1][1]-(x-tx*24),rows[1][2]-(y-ty*24)))
            for r in rows:
                assert r[10+k*2]<.01 and r[12-k*2]>.99 and r[6]>0
            ramp=min(1,max(0,(speed-25)/240))
            w=ramp*ramp*(3-2*ramp)
            expected=14.5*source*speed/300*(.27+.73*w)/60
            data['paceError'].append(abs(expected-rows[1][9]))
            assert rows[0][9]<=0 and all(r[9]>=0 for r in rows[1:])
            amount=sum(r[9] for r in rows[1:])
            data['amount'].append(amount)
            if speed==0:data['still'].append(amount)
            if speed<220:continue
            for j,side in enumerate(['l','r']):
                air=float(pose[f'gap_{side}'])
                sole=rows[2+j*2]
                plume=rows[3+j*2]
                assert plume[3]>sole[3] and sole[7]*plume[7]<0
                if air<.5:data['ground'].append(sole[9])
                if air>14:data['flight'].append(sole[9])
                data['high'].append(plume[3])
                data['low'].append(sole[3])
        assert max(data['error'])<.003 and max(data['paceError'])<.0001
        # Speed is exported to 5 decimals. A spline derivative at the rest
        # knot can be a nonzero roundoff. The GPU drops concentrations below
        # 6.6e-4. The test threshold is deliberately far below that cutoff.
        assert not data['still'] or max(data['still'])<1.e-9
        if int(number('FlowMode',7))==6:assert len(data['still'])>25
        assert data['flight'] and data['ground']
        assert statistics.mean(data['ground'])>2.*statistics.mean(data['flight'])
        def avg(key):return round(statistics.fmean(data[key]),6) if data[key] else None
        results.append(dict(name=name,steps=len(by),sourcesPerStep=6,stillSteps=len(data['still']),
            stationaryMass=max(data['still'],default=None),lowFootCm=avg('low'),liftedCm=avg('high'),
            meanImpact=avg('ground'),meanRaised=avg('flight'),meanMass=avg('amount'),
            maxCenterErrorCm=max(data['error']),maxPaceError=max(data['paceError'])))
    return results
if __name__=='__main__':
    folder=P(sys.argv[1])
    d=audit(folder)
    (folder/'Emitters.json').write_text(json.dumps(d,indent=2)+'\n','utf-8')
    print(d)
