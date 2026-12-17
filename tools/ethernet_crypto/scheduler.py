"""Matched runs on the lab NUCLEO. One session per image."""
from run_board import series, Rig, Path, time, argparse, stream_tests
from analyze import process
import sys
modes=[('manual','manual',1,0,1),('periodic','periodic',40,500,1)]+[('burst'+str(i),'burst',100,i,4) for i in (100,50,20,10)]
def run(root,sv,build=None):
    r=Rig(build or ('ec-sv' if sv else 'ethernet_crypto'),root)
    r.flash()
    r.provision()
    for args in modes:
        if sv:
            from trace_ec import record
            with record(r,args[0]):
                r.sender(*args)
            r.uart(args[0])
            st=r.snapshot(args[0])
        else:
            st=series(r,*args,verify=False)
        assert st['ok']==st['selected']==st['adu']
    process(root,[m[0] for m in modes])
    print('PASS',root)
if __name__=='__main__':
    assert sys.argv[1] in ('control','sv')
    run(Path(sys.argv[2]),sys.argv[1]=='sv',*sys.argv[3:])
