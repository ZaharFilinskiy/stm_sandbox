"""Observe an armed normal build across a TIM5 wrap without changing the counter."""
from rig import Rig
import time,struct,sys,csv
from pathlib import Path
r=Rig('ethernet_crypto',Path(sys.argv[1]))
r.identify()
r.sym['timer']=(0x40000c24,4)
with (r.out/'tim5.csv').open('x') as f:
    w=csv.writer(f)
    w.writerow(['host_s','cnt','selected','tx_ds'])
    start=time.monotonic()
    prev=None
    wrap=False
    ticks=0
    for i in range(16):
        if i:time.sleep(4.6)
        t=time.monotonic()
        data=r.access(['timer','ec_stats'])
        at=(t+time.monotonic())/2-start
        st=r.stats(data)
        x=struct.unpack('<I',data['timer'])[0]
        w.writerow([at,x,st['selected'],st['packets']])
        f.flush()
        assert st['armed']==1
        if prev is None:
            baseline=(st['selected'],st['packets'])
            t0=at
        else:
            assert (st['selected'],st['packets'])==baseline
            ticks+=(x-prev)&0xffffffff
            wrap|=x<prev
        prev=x
    freq=ticks/(at-t0)
    print('wrap',wrap,'Hz estimate',freq,'counters',baseline)
    assert wrap and 62e6<freq<66e6
r.sender('after-wrap','manual',1,0)
st=r.snapshot('after-wrap')
assert st['packets']==baseline[1]+4 and st['ok']==st['selected']
r.uart('after-wrap')
print('PASS idle/wrap')
