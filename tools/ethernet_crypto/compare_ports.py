"""Compare uninstrumented, matched Ascon runs only. Times in nominal microseconds."""
import csv,math,statistics as st,sys
from pathlib import Path
from analyze import rows
def summarize(d):
    data=rows(d/'timing.csv')
    assert len(data)==441 and [int(r['id']) for r in data]==list(range(1,442))
    stats=rows(d/'burst10-stats.csv')[0]
    assert [int(stats[k]) for k in ('selected','ok','adu','packets','clock_hz')]==[441,441,441,1764,64000000]
    result=[]
    for name in dict.fromkeys(r['series'] for r in data):
        frames=[r for r in data if r['series']==name]
        requests=sorted(rows(d/(name+'.csv')),key=lambda r:int(r['seq']))
        assert [r['tid'] for r in frames]==[r['tid'] for r in requests]
        assert all(r['bytes']=='66' and r['packets']=='4' for r in frames)
        assert all(r['status']=='ok' for r in requests)
        for key in ('copy','queue','aead','prepare','radio','total','rtt'):
            values=sorted([float(r['elapsed_ms'])*1000 for r in requests] if key=='rtt' else
                          [float(r[key+'_us']) for r in frames])
            n=len(values)
            result.append([d.parent.name,name,key,n,*[round(v,4) for v in (
              values[0],st.mean(values),st.median(values),values[math.ceil(n*.95)-1],
              values[-1],values[-1]-values[0],st.pstdev(values))]])
    return result
def save(path,records):
    with path.open('w') as f:
        w=csv.writer(f)
        w.writerow('platform series stage n min_us mean_us median_us p95_us max_us range_us sigma_us'.split())
        w.writerows(records)
if __name__=='__main__':
    root=Path(sys.argv[1])
    result=[]
    for name in ('BareMetal','FreeRTOS','Zephyr'):
        vals=summarize(root/name/'control')
        if name!='FreeRTOS':save(root/name/'metrics.csv',vals)
        result.extend(vals)
    save(root/'comparison.csv',result)
