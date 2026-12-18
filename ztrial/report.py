import csv, statistics as s
from pathlib import Path
p=Path(__file__).parent/'results'
def rows(name,tag,n):
    lines=(p/(name+'.txt')).read_text().splitlines()
    assert tag+'_DONE' in lines and not any('FAIL' in x for x in lines)
    data=[[int(i) for i in x.split(',')[1:]] for x in lines if x.startswith(tag+',')]
    assert [x[0] for x in data]==list(range(1,n+1))
    return data
def save(name,header,data):
    with (p/(name+'.csv')).open('w',newline='') as f:
        w=csv.writer(f)
        w.writerow(header.split())
        w.writerows(data)
def stats(x):
    return [s.median(x),sorted(x)[(95*len(x)-1)//100],max(x)]
raw=[]
summary=[]
for name in ['initial','zephyr','stubbm','stubrt','linux']:
    data=rows(name,'STUB',100)
    for row in data:
        i,a,b,c,t,v=row
        assert v==1 and abs(a+b+c-t)<=3 and min(a,b,c)>0
        raw.append([name,*row])
    for label,x in zip(['seal','fragment','stub','total','before_stub'],[*list(zip(*data))[1:5],[r[1]+r[2] for r in data]]):
        summary.append([name,label,len(x),*stats(x)])
        if label=='total': print(summary[-1])
save('raw','run id seal_ns fragment_ns stub_ns total_ns verified',raw)
timer=rows('zephyr','TIMER',80)
save('timer','id load callback_to_thread_ns',[[i,int(i>40),t] for i,t in timer])
for label,group in [('idle',timer[:40]),('busy',timer[40:])]:
    summary.append(['zephyr',label,40,*stats([t for i,t in group])])
    print(summary[-1])
save('summary','run metric n median_ns p95_ns max_ns',summary)
