import csv,math,statistics as st
from pathlib import Path
d=Path(__file__).parent/'final'
def read(name):
 with (d/(name+'.csv')).open(encoding='utf-8-sig') as f:return list(csv.DictReader(f))
def write(name,header,rows):
 with (d/(name+'.csv')).open('w',newline='') as f:
  w=csv.writer(f,lineterminator='\n');w.writerow(header.split());w.writerows(rows)
summary=[];cpu=[];events=[]
def stats(run,case,stage,x):
 summary.append([run,case,stage,len(x),*[round(v,3) for v in (min(x),st.mean(x),st.median(x),sorted(x)[math.ceil(.95*len(x))-1],max(x),max(x)-min(x),st.pstdev(x))]])
for mode in ('ascon','ccm'):
 for run in ('base','trace'):
  tag=run+'-'+mode
  rows=read(tag)
  cases=[(1,500),(40,500),(100,100),(100,50),(100,20),(100,10)] if mode=='ascon' else [(40,100)]
  assert len(rows)==sum(n for n,_ in cases)
  offset=0
  if run=='trace':
   ev=read(tag+'-events');assert len(ev)==len(rows)
   samples=[{k:int(v) for k,v in r.items()} for r in read(tag+'-cpu')]
   origin=samples[0]['ns']
   for a,b in zip(samples,samples[1:]):
    delta={k:b[k]-a[k] for k in b}
    assert min(delta.values())>=0
    load=[100*delta[f'cpu{i}_busy']/delta[f'cpu{i}_total'] for i in range(2)]
    cpu.append([mode,b['ns'],round((b['ns']-origin)/1e6,3),round(delta['ns']/1e6,3),*[round(v,4) for v in load+[st.mean(load)]+[100*delta[k+'_ns']/delta['ns'] for k in ('server','rx','crypto')]],delta['voluntary'],delta['involuntary']])
  for n,ms in cases:
   case=f'{n}-{ms}'
   pc=read(tag+'-'+case);assert len(pc)==n
   batch=rows[offset:offset+n]
   for i,(r,p) in enumerate(zip(batch,pc),offset):
    assert (int(r['id']),r['tid'],r['bytes'],r['packets'],r['drops'],r['verified'])==(i+1,p['tid'],'66','4','0','1')
    assert p['status']=='ok' and p['response_hex']==p['request_hex'][:4]+'000000050103020000'
    durations=[int(r[k+'_ns']) for k in ('copy','queue','aead','prepare')]
    assert sum(durations)==int(r['pre_radio_ns'])
    if run=='trace':
     e=ev[i];assert e['id']==r['id']
     times=[int(e[k+'_ns']) for k in ('rx','queued','start','sealed','ready','verified')]
     assert [b-a for a,b in zip(times,times[1:])][:4]==durations
     for stage,a,b in zip(('copy','queue','aead','prepare','verify'),times,times[1:]):
      events.append([mode,case,i+1,r['tid'],stage,a,b,(a-origin)/1000,(b-a)/1000])
   offset+=n
   for stage in ('copy','queue','aead','prepare','pre_radio'):
    stats(tag,case,stage,[int(r[stage+'_ns'])/1000 for r in batch])
   stats(tag,case,'rtt',[float(p['elapsed_ms'])*1000 for p in pc])
   if n>1:stats(tag,case,'interval',[(float(b['sent_s'])-float(a['sent_s']))*1e6 for a,b in zip(pc,pc[1:])])
write('cpu_load','algorithm end_ns elapsed_ms interval_ms cpu0_pct cpu1_pct system_pct server_pct rx_pct crypto_with_verify_pct voluntary_switches involuntary_switches',cpu)
write('timeline','algorithm series id tid stage start_ns end_ns start_us duration_us',events)
net=read('net');pc=read('net-client')
assert len(pc)==4000 and all(p['status']=='ok' for p in pc)
assert len(net)==80
for i in range(2):
 x=[int(r['delay_ns'])/1000 for r in net if int(r['load'])==i]
 assert len(x)==40
 stats('timer',i,'delay',x)
 print('late >1ms',i,sum(t>1000 for t in x))
write('summary','run series stage n min_us mean_us median_us p95_us max_us range_us sigma_us',summary)
for r in summary:
 if r[0]=='timer' or r[1] in ('100-10','40-100') and r[2] in ('pre_radio','aead','interval'):print(*r)
for m in ('ascon','ccm'):
 t=[r for r in events if r[0]==m and r[1] in ('100-10','40-100')]
 a=[r for r in cpu if r[0]==m and t[0][5]<=r[1]<=t[-1][6]]
 print(m,len(a),[round(st.mean(r[i] for r in a),3) for i in range(4,10)])
