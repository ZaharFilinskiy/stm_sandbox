"""Decode the SystemView packet subset used by firmware/trace.c."""
from pathlib import Path
from struct import unpack_from
from collections import Counter
import csv
names={2:'irq+',3:'irq-',4:'run',5:'out',6:'ready',7:'block',15:'begin',16:'end',17:'idle'}
tasks={114:'radio',108:'lwip',99:'cli'}
def decode(d):
    raw=(d/'trace.ram').read_bytes()
    n,loss,init=unpack_from('<3I',raw)
    print(d.name,n,loss,init)
    assert n and not loss
    stream=raw[12:12+n]
    assert stream[:10]==bytes(10)
    i=10
    def number():
        nonlocal i
        value=shift=0
        while True:
            b=stream[i]
            i+=1
            value|=(b&127)<<shift
            if b<128:return value
            shift+=7
    t=0
    events=[]
    while i<n:
        typ=number()
        if typ in (24,14,27,31):
            size=number()
            i+=size
        elif typ==9:
            number();number()
            size=number()
            i+=size
        elif typ==21:
            for _ in range(4):number()
        elif typ in (2,4,6,7,12,15,16,27):
            arg=number()
            if typ==7:number()
            if typ==12:t=arg
        elif typ not in (3,5,10,11,17):
            raise ValueError((i,typ,stream[i-10:i+10]))
        t+=number()
        if typ in names:
            entity=tasks.get(arg,arg) if typ in (4,6,7) else arg if typ==2 else {1:'RX',2:'AEAD',3:'RF'}[arg] if typ in (15,16) else ''
            events.append((t,names[typ],entity))
    assert i==n and typ==11
    print(Counter((e[1],e[2]) for e in events))
    with (d/'events.csv').open('w') as out:
        w=csv.writer(out)
        w.writerow(['tick','us_from_start','event','context'])
        w.writerows((t,(t-events[0][0])/64,k,v) for t,k,v in events)
    return events

import bisect,sys,cairo,statistics
def render(d,spans,t0,scale):
    surface=cairo.ImageSurface(cairo.FORMAT_RGB24,1510,488)
    c=cairo.Context(surface)
    def color(v):c.set_source_rgb(*(n/255 for n in bytes.fromhex(v)))
    def text(x,y,s,size=17,bold=False):
        color('193752');c.select_font_face('DejaVu Sans',0,int(bold));c.set_font_size(size)
        c.move_to(x,y);c.show_text(s)
    color('ffffff');c.paint()
    text(32,42,('Zephyr' if b'O=Zephyr' in (d/'trace.SVDat').read_bytes()[:256] else 'FreeRTOS')+'   /   '+d.name+'      •      '+('Первый выбранный кадр' if d.name!='idle' else 'Без запросов'),25,True)
    text(32,76,'Сверху — выполнение на M7. Нижние дорожки показывают полное время вызовов, включая вытеснения.',16)
    for i in range(11):
        x=236+122*i
        color('dbe5ee');c.rectangle(x,109,1,318);c.fill()
        text(x-9,457,'%g'%((i-1)*scale/10),15)
    text(32,457,'Время, мс',16)
    labels=['lwip','radio','cli','idle','irq','AEAD','RF']
    colors=['078374','2668b1','733ca5','9daeba','bc3461','e58f21','456878']
    for j,label in enumerate(['Ethernet / Modbus','Радиозадача','Консоль UART','Простой','SysTick / IRQ','Шифрование','Вызовы радио']):
        text(32,137+j*45,label,17,True)
    for a,b,key in spans:
        x=max(236,358+(a-t0)*1220/(64000*scale))
        y=min(1456,358+(b-t0)*1220/(64000*scale))
        if y<=x:continue
        j=labels.index(key)
        color(colors[j]);c.rectangle(x,116+j*45,max(1,y-x),26);c.fill()
    surface.write_to_png(str(d/'timeline.png'))

def report(d):
    e=decode(d)
    markers={}
    spans=[]
    active=None
    stack=[]
    for t,k,v in e:
        if k in ('run','out','idle','irq+','irq-'):
            if active:spans.append((prev,t,active))
            if k=='irq+':stack.append(active);active='irq'
            elif k=='irq-':active=stack.pop()
            else:active=v if k=='run' else 'idle' if k=='idle' else None
            prev=t
        if k=='begin':
            assert v not in markers
            markers[v]=t
        if k=='end':
            a=markers.pop(v)
            if v!='RX':spans.append((a,t,v))
    assert not markers and not stack
    def times(k,v):return [t for t,b,x in e if b==k and x==v]
    rx=times('begin','RX')
    aa=times('begin','AEAD')
    tx=times('end','RF')
    with (d.parent/(d.name+'-frames.csv')).open() as f:frames=list(csv.DictReader(f))
    if rx:frames=frames[-len(rx):]
    assert len(rx)==len(aa)==len(frames) and len(tx)==sum(int(f['sent']) for f in frames)
    with (d/"intervals.csv").open("w") as out:
        w=csv.writer(out); w.writerow(["context","start_us","end_us","duration_us"])
        w.writerows((k,(a-e[0][0])/64,(b-e[0][0])/64,(b-a)/64) for a,b,k in spans)
    with (d/"contexts.csv").open("w") as out:
        w=csv.writer(out); w.writerow(["context","count","total_us","median_us","max_us"])
        for key in sorted({x[2] for x in spans}):
            v=[(b-a)/64 for a,b,k in spans if k==key]
            w.writerow([key,len(v),sum(v),statistics.median(v),max(v)])
    render(d,spans,rx[0] if rx else e[0][0]+64000,150 if d.name=='ccm' else 5)
    if not rx:return
    ticks=[a for a,b,c in e]
    idx=0
    delays=[];interruptions=[];other=[]
    with (d/'schedule.csv').open('w') as f:
        w=csv.writer(f);w.writerow(['id','tid','rx_marker_tick','ready_to_run_us','resumes','lwip_runs','cli_runs','irq_count','radio_cpu_us','wall_us'])
        for r,a,b in zip(frames,rx,aa):
            idx+=int(r['sent'])
            end=tx[idx-1]
            delta=(a-int(r['rx']))&0xffffffff
            assert delta<64000,(r,a,delta)
            group=e[bisect.bisect_left(ticks,b):bisect.bisect_right(ticks,end)]
            counts=Counter((k,v) for t,k,v in group)
            nr=counts['run','radio']
            interruptions.append(nr)
            other.append(counts['run','cli'])
            ready=next((t for t,k,v in e[bisect.bisect_left(ticks,a):bisect.bisect_left(ticks,b)] if k=='ready' and v=='radio'),None)
            delay=''
            if ready:
                run=next(t for t,k,v in e[bisect.bisect_left(ticks,ready):] if k=='run' and v=='radio')
                delay=(run-ready)/64
                delays.append(delay)
            cpu=sum(max(0,min(y,end)-max(x,b)) for x,y,k in spans if k=='radio' and x<end and y>b)/64
            w.writerow([r['id'],r['tid'],a,delay,nr,counts['run','lwip'],other[-1],sum(k=='irq+' for t,k,v in group),cpu,(end-a)/64])
    print('SUMMARY',d.name,len(rx),len(tx),Counter(interruptions),sum(other),statistics.median(delays) if delays else '-')
if __name__=='__main__':
    for name in sys.argv[1:]:report(Path(name))
