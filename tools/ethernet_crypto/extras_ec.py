"""Additional idle, split/coalesced stream and AES timing traces."""
import sys
from run_board import Rig, Path, stream_tests, time
from trace_ec import record
root=Path(sys.argv[1])
for build,labels in [('ec-sv',['idle','stream']),('ec-ccm-sv',['ccm'])]:
    r=Rig((sys.argv[2] if len(sys.argv)>2 else '')+build,root/build)
    r.flash()
    r.provision()
    for label in labels:
        with record(r,label):
            if label=='stream':stream_tests(r,False)
            elif label=='idle':time.sleep(2)
            else:
                r.cooldown=1.6
                r.sender(label,'periodic',40,100)
        st=r.snapshot(label)
        r.uart(label)
        assert st['selected']==st['ok']
        if label=='idle':assert not st['packets']
        if label=='stream':assert st['adu']==17 and st['bad_mbap']==3
        if label=='ccm':assert st['adu']==40
