import csv,struct,sys,statistics as st,math,collections
from pathlib import Path
mode=sys.argv[1];d=Path(__file__).parent/mode
buf=(d/'dump.bin').read_bytes()
ne,nr,nc,nt,nf,np,overflow,drops=struct.unpack_from('<8I',buf)
print(mode,ne,nr,nc,nt,nf,np,overflow,drops)
pos=32
def take(fmt,n):
 global pos
 f=struct.Struct('<'+fmt);end=pos+n*f.size
 rows=list(f.iter_unpack(buf[pos:end]));pos=end;return rows
def save(name,header,rows):
 with (d/(name+'.csv')).open('w',newline='') as f:
  w=csv.writer(f);w.writerow(header.split());w.writerows(rows)
def stats(x):
 return [len(x),round(st.median(x),3),sorted(x)[math.ceil(.95*len(x))-1],max(x),sum(t>1000 for t in x)]
ev=[(t,name.split(b'\0')[0].decode()) for t,name in take('I12s',ne)]
rx,app,tx=[take('II',n) for n in (nr,nc,nt)]
frames=take('11I',nf);ticks=take('4I',np)
assert pos==len(buf)
intervals=[(a,b,b-a,name) for (a,name),(b,_) in zip(ev,ev[1:])]
save('switches','start_us end_us duration_us task',intervals)
def load(lo,hi):
 c=collections.Counter()
 for a,b,_,name in intervals:
  if b>lo and a<hi:c[name]+=min(b,hi)-max(a,lo)
 return [(k,v,round(100*v/(hi-lo),4)) for k,v in c.items()]
print(load(ev[0][0],ev[-1][0]))
save('load','task scheduled_us percent',load(ev[0][0],ev[-1][0]))
if np:
 assert np==80 and all(t[1]>0 for t in ticks)
 rows=[(i+1,i>=40,*t,t[2]-t[1],t[1]-ticks[0][1]-i*500000) for i,t in enumerate(ticks)]
 save('timer','event loaded tick tick_us run_us requests dispatch_us tick_drift_us',rows)
 for group in (rows[:40],rows[40:]):print('timer',stats([r[-2] for r in group]),group[-1])
pc=[]
for p in sorted(d.glob('pc*.csv')):
 for r in csv.DictReader(p.open()):
  assert r['status']=='ok' and r['response_hex']==r['request_hex'][:4]+'000000050103020000'
  pc.append((p.stem,int(r['tid']),float(r['sent_s']),round(float(r['elapsed_ms'])*1000)))
print('pc',len(pc))
save('frames','id tid bytes fragments copy_ns queue_ns aead_ns prepare_ns pre_radio_ns drops verified',frames)
assert not overflow and not drops
if nf:assert all(r[2:4]==(66,4) and r[-1]==1 for r in frames)
assert len(pc)==nr==nc
# A TCP segment can carry more than one ADU. Do not invent missing timestamps.
joined=[];j=0
for p,r,a in zip(pc,rx,app):
 assert p[1]==r[0]==a[0]
 t=tx[j] if j<len(tx) and tx[j][0]==p[1] and tx[j][1]>=a[1] else None
 if t:j+=1
 joined.append((*p,r[1],a[1],t[1] if t else '',a[1]-r[1],t[1]-a[1] if t else '',t[1]-r[1] if t else '',p[-1]-t[1]+r[1] if t else ''))
assert j==nt,(j,nt)
save('rtt','series tid sent_s rtt_us rx_us app_us link_us to_app_us to_driver_us board_us residual_us',joined)
groups=[];loads=[]
for g in sorted(set(p[0] for p in pc)):
 x=[v for v in joined if v[0]==g]
 q=stats([r[3] for r in x])
 print(g,q,stats([r[-2] for r in x if r[-2]!='']))
 groups.append([g,*q,round(1000*(x[-1][2]-x[0][2])/(len(x)-1),4) if len(x)>1 else '',sum(r[-2]=='' for r in x)])
 if len(x)>1:
  for row in load(x[0][4],x[-1][4]):loads.append([g,*row])
save('series','series n median_us p95_us max_us over_1ms mean_period_ms missing_link',groups)
save('series_load','series task scheduled_us percent',loads)
# Full 100 ms windows, clipped at switches. No interpolation across task boundaries.
names=sorted(set(e[1] for e in ev))
bins=collections.defaultdict(collections.Counter)
for a,b,_,name in intervals:
 while a<b:
  k=a//100000;end=min(b,(k+1)*100000)
  bins[k][name]+=end-a;a=end
save('cpu100ms','start_ms busy_pct '+' '.join(n.replace(' ','_') for n in names),[[k*100,100-v['IDLE']/1000,*[v[n]/1000 for n in names]] for k,v in sorted(bins.items()) if sum(v.values())==100000])
if np:
 save('timer_load','phase task scheduled_us percent',[[label,*v] for label,lo,hi in [('normal',ev[0][0],ticks[39][2]),('loaded',ticks[39][2],ticks[79][2])] for v in load(lo,hi)])

