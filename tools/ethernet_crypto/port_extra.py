"""Extra numerical baselines on bare metal and Zephyr."""
from run_board import Rig,Path,stream_tests,time,series
from analyze import process
import sys
root=Path(sys.argv[1])
platform=sys.argv[2]
assert platform in ('bare','zephyr')
build='bare-ethernet_crypto' if platform=='bare' else 'zephyr-ec'
r=Rig(build,root/'extra')
r.flash()
r.provision()
time.sleep(2)
st=r.snapshot('idle')
assert st['packets']==st['selected']==0
stream_tests(r,False)
st=r.snapshot('stream')
r.uart('stream')
assert st['adu']==17 and st['bad_mbap']==3 and st['selected']==st['ok']
r=Rig(build+'-ccm',root/'ccm')
r.flash()
r.provision()
r.cooldown=2
st=series(r,'benchmark','periodic',40,100,verify=False)
assert st['ok']==40
process(r.out,['benchmark'])
print('PASS extras',platform)
