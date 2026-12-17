from pathlib import Path
import csv,statistics as st,math,sys
root=Path(sys.argv[1] if len(sys.argv)>1 else '.')
def read(name):
 with (root/name).open(encoding='utf-8-sig') as f:return list(csv.DictReader(f))
def report(label,x):
 print(label,len(x),*[round(v,3) for v in (st.median(x),sorted(x)[math.ceil(.95*len(x))-1],max(x),st.pstdev(x))])
for mode in ['ascon','ccm']:
 rows=read('ref-'+mode+'.csv')
 cases=[(1,500),(40,500),(100,100),(100,50),(100,20),(100,10)] if mode=='ascon' else [(40,100)]
 assert len(rows)==sum(n for n,_ in cases)
 offset=0
 for n,ms in cases:
  batch=rows[offset:offset+n]
  pc=read(f'ref-{mode}-{n}-{ms}.csv')
  assert len(pc)==n
  for k,(r,p) in enumerate(zip(batch,pc)):
   assert (r['id'],r['tid'],r['bytes'],r['packets'],r['drops'],r['verified'])==(str(offset+k+1),p['tid'],'66','4','0','1')
   assert p['status']=='ok' and p['response_hex']==p['request_hex'][:4]+'000000050103020000'
   assert sum(int(r[x+'_ns']) for x in ['copy','queue','aead','prepare'])==int(r['pre_radio_ns'])
  offset+=n
  for x in ['copy','queue','aead','prepare','pre_radio']:
   report(f'{mode}-{n}-{ms}-{x}',[int(r[x+'_ns'])/1000 for r in batch])
  report(f'{mode}-{n}-{ms}-rtt',[float(p['elapsed_ms'])*1000 for p in pc])
  if n>1: print('mean_period_ms',float(pc[-1]['sent_s'])*1000/(n-1))
timer=read('timer.csv')
for load in ('0','1'):
 values=[int(r['delay_ns'])/1000 for r in timer if r['load']==load]
 assert len(values)==40
 report('timer-'+load,values)
