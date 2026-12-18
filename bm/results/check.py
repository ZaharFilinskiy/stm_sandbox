import csv,statistics as st,math
from pathlib import Path
d=Path(__file__).parent
summary=[]
for mode in ('ascon','ccm'):
 rows=[line.split(',')[1:] for line in (d/f'{mode}-uart.txt').read_text().splitlines() if line.startswith('ROW,')]
 cases=[(1,500),(40,500),(100,100),(100,50),(100,20),(100,10)] if mode=='ascon' else [(40,100)]
 assert len(rows)==sum(n for n,_ in cases)
 offset=0
 for n,ms in cases:
  pc=list(csv.DictReader((d/f'{mode}-{n}-{ms}.csv').open()))
  assert len(pc)==n
  batch=rows[offset:offset+n]
  for i,(r,p) in enumerate(zip(batch,pc),offset+1):
   assert r[:4]==[str(i),p['tid'],'66','4'] and r[9:]==['0','1'],r
   assert p['status']=='ok' and p['response_hex']==p['request_hex'][:4]+'000000050103020000'
   assert 0<=int(r[8])-sum(map(int,r[4:8]))<=3
  offset+=n
  for k,label in enumerate(['copy','queue','aead','prepare','pre_radio','rtt'],4):
   v=[int(r[k])/1000 for r in batch] if k!=9 else [float(p['elapsed_ms'])*1000 for p in pc]
   summary.append([mode,n,ms,label,*[round(t,3) for t in (st.median(v),sorted(v)[math.ceil(.95*n)-1],max(v),st.pstdev(v))]])
   if ms==10 or mode=='ccm':print(*summary[-1])
with (d/'summary.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow('mode n interval_ms stage median_us p95_us max_us sigma_us'.split());w.writerows(summary)
