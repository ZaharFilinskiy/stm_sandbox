from pathlib import Path
import csv,statistics as st,math
root=Path(__file__).parent
def data(p):return list(csv.DictReader(p.open()))
def stats(v):
 return [len(v),round(st.median(v),3),round(sorted(v)[math.ceil(.95*len(v))-1],3),round(max(v),3),sum(i>1000 for i in v)]
rows=[];loads=[];timers=[]
for d in sorted(root.iterdir()):
 if not (d/'rtt.csv').exists():continue
 rr=data(d/'rtt.csv')
 for case in sorted(set(r['series'] for r in rr)):
  batch=[r for r in rr if r['series']==case]
  for field in ['rtt_us','to_app_us','to_driver_us','board_us']:
   rows.append([d.name,case,field,*stats([int(r[field]) for r in batch if r[field]])])
 if d.name.endswith('ab'):
  for label,ids in [('nagle',[0,3,4]),('nodelay',[1,2,5])]:
   for field in ['rtt_us','board_us']:
    rows.append([d.name,label,field,*stats([int(r[field]) for r in rr if int(r['series'][2:]) in ids and r[field]])])
 if d.name.endswith('timer'):
  for label in ['False','True']:
   ts=[r for r in data(d/'timer.csv') if r['loaded']==label]
   timers.append([d.name,label,*stats([int(r['dispatch_us']) for r in ts]),max(abs(int(r['tick_drift_us'])) for r in ts)])
  for r in data(d/'timer_load.csv'):
   loads.append([d.name,*r.values()])
  continue
 if not d.name.endswith('ab'):
  f=data(d/'frames.csv')
  assert len(f)==len(rr)
  for i,(a,b) in enumerate(zip(f,rr)):
   assert int(a['id'])==i+1 and a['tid']==b['tid'] and a['drops']=='0'
  for field in ['pre_radio_ns','aead_ns','queue_ns']:
   rows.append([d.name,case,field.replace('_ns','_us'),*stats([int(r[field])/1000 for r in f[-len(batch):]])])
 for r in data(d/'series_load.csv'):
  loads.append([d.name,*r.values()])
for file,h,values in [('summary','run series metric n median_us p95_us max_us over_1ms',rows),('tasks','run series task scheduled_us percent',loads),('timers','run loaded n median_us p95_us max_us over_1ms max_abs_tick_drift_us',timers)]:
 with (root/(file+'.csv')).open('w',newline='') as f:
  w=csv.writer(f);w.writerow(h.split());w.writerows(values)
