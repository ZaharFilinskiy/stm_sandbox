"""Analyze consecutive SWD ring snapshots. Refuse missing rows instead of extrapolating."""
import csv,math,statistics,sys
from pathlib import Path

if not __debug__:
    raise RuntimeError("Run analysis without -O to enable validation")

def rows(path):
    with path.open() as f:return list(csv.DictReader(f))

def elapsed(a,b):return ((b-a)&0xffffffff)/64

def summary(values):
    return [round(x,4) for x in (statistics.median(values),
            sorted(values)[math.ceil(.95*len(values))-1],max(values))]

def process(folder,labels):
    previous=dict.fromkeys(('done','ok','packets','selected','adu','overflow','failed'),0)
    stats=[]
    times=[]
    for label in labels:
        st={k:int(v) for k,v in rows(folder/(label+'-stats.csv'))[0].items()}
        delta={k:st[k]-previous[k] for k in previous}
        previous=st
        if label=='stream':break
        requests=sorted(rows(folder/(label+'.csv')),key=lambda r:int(r['seq']))
        assert len(requests)==delta['adu'] and all(r['status']=='ok' for r in requests)
        records=rows(folder/(label+'-frames.csv'))[-delta['done']:]
        assert len(records)==delta['done']==delta['ok']==delta['selected']
        if len(records)==len(requests) and all(int(r['len'])==66 for r in records):
            assert [r['tid'] for r in records]==[r['tid'] for r in requests]
        ts=[float(r['sent_s']) for r in requests]
        span=ts[-1]-ts[0]
        metrics=[]
        for r in records:
            a={k:int(v) for k,v in r.items()}
            assert not a['result'] and a['sent']==(a['len']+47)//24
            ticks=[a[k] for k in ['rx','queued','start','end','spi','tx']]
            v=[elapsed(x,y) for x,y in zip(ticks,ticks[1:])]+[elapsed(ticks[0],ticks[-1])]
            assert abs(sum(v[:5])-v[5])<1e-6
            times.append([label,a['id'],a['tid'],a['len'],a['sent'],*v])
            metrics.append(v)
        assert sum(int(r['sent']) for r in records)==delta['packets']
        for metric,series in zip(['copy','queue','aead','prepare','radio','total','rtt'],
                                 [*zip(*metrics),[float(r['elapsed_ms'])*1000 for r in requests]]):
            stats.append([label,len(series),metric,*summary(series),delta['packets'],
                          round((len(ts)-1)/span,4) if span else '',
                          round(1000*span/(len(ts)-1),4) if span else ''])
        if span:
            ticks=sum((int(y['rx'])-int(x['rx']))&0xffffffff for x,y in zip(records,records[1:]))
            print(label,'RX tick estimate MHz',round(ticks/span/1e6,4))
    for file,header,data in [
        ('timing','series id tid bytes packets copy_us queue_us aead_us prepare_us radio_us total_us',times),
        ('summary','series n stage median_us p95_us max_us packets req_per_s mean_ms',stats)]:
        with (folder/(file+'.csv')).open('w') as f:
            w=csv.writer(f)
            w.writerow(header.split())
            w.writerows(data)

if __name__=='__main__':
    for arg in sys.argv[1:]:
        folder=Path(arg)
        process(folder,['benchmark'] if (folder/'benchmark.csv').exists() else
            ['manual','periodic','burst100','burst50','burst20','burst10'])
