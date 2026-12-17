"""Run only on the dedicated lab board. This flashes the bootable CM7 app."""
import argparse, socket, struct, time, csv, hashlib
from pathlib import Path
from rig import Rig, HOST, ROOT, request

def exact(sock,n):
    buf=b''
    while len(buf)<n:
        block=sock.recv(n-len(buf))
        if not block:raise EOFError()
        buf+=block
    return buf

def connect():
    s=socket.create_connection((HOST,502),timeout=3)
    s.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
    return s

def stream_tests(r, capture=True):
    q=request(501,1,0,1)
    with connect() as s:
        for data in [q[:3],q[3:7],q[7:]]:
            s.sendall(data)
            time.sleep(.04)
        assert exact(s,11)==q[:4]+bytes.fromhex('00050103020000')
        s.sendall(b''.join(request(j,1,j,1) for j in range(1,9)))
        for j in range(1,9):
            assert exact(s,11)==struct.pack('>HHHBBBH',j,0,5,1,3,2,j)
        time.sleep(.12)
        if capture:r.snapshot('joined',True)
        s.sendall(request(10,1,0,125))
        assert exact(s,259)==struct.pack('>HHHBBB125H',10,0,253,1,3,250,*range(125))
        for req,code in [(request(11,1,124,2),2),(request(12,1,0,0),3),
                         (request(13,1,0,126),3),(request(14,2,0,1),11),
                         (q[:7]+b'\x06'+q[8:],1),(q[:5]+b'\x02\x01\x03',3)]:
            s.sendall(req)
            assert exact(s,9)==req[:4]+bytes([0,3,req[6],req[7]|128,code])
    time.sleep(.3)
    for pid,length in [(1,6),(0,1),(0,255)]:
        with connect() as s:
            s.sendall(struct.pack('>HHH',42,pid,length))
            try:assert s.recv(1)==b''
            except ConnectionResetError:pass
        time.sleep(.15)
    with connect() as s:
        s.sendall(q)
        assert exact(s,11)==q[:4]+bytes.fromhex('00050103020000')
    time.sleep(.3)
    print('PASS split, joined, 125 registers, exceptions, bad MBAP, reconnect')

def series(r,label,mode,n,ms,win=1,verify=True):
    r.sender(label,mode,n,ms,win)
    with (r.out/(label+'.csv')).open() as f:
        rows=list(csv.DictReader(f))
    assert len(rows)==n and all(x['status']=='ok' and x['response_hex'].replace(' ','').lower().endswith('0103020000') for x in rows)
    r.uart(label)
    st=r.snapshot(label,verify)
    assert st['selected']==st['overflow']+st['done']
    assert st['done']==sum(st[x] for x in ['ok','failed','no_key','aead_error'])
    return st

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['ascon','ccm','faults','normal','stream'])
    parser.add_argument('output',type=Path)
    a=parser.parse_args()
    build={'ccm':'ec-ccm','normal':'ethernet_crypto'}.get(a.mode,'ec-test')
    r=Rig(build,a.output.resolve())
    print(build,hashlib.sha256(r.elf.read_bytes()).hexdigest())
    r.flash()
    st=r.snapshot('idle')
    assert st['listener'] and not st['armed'] and st['packets']==0
    if a.mode=='faults':
        st=series(r,'locked','manual',1,0,verify=False)
        assert st['no_key']==1 and st['packets']==0
    r.provision()
    if a.mode in ('ccm','normal'):
        if a.mode=='ccm': r.cooldown=1.5
        series(r,'benchmark','periodic',40,100,verify=False)
    elif a.mode=='ascon':
        series(r,'manual','manual',1,0)
        series(r,'periodic','periodic',40,500)
        for ms in [100,50,20,10]:
            series(r,'burst'+str(ms),'burst',100,ms,4)
    elif a.mode=='stream':
        stream_tests(r)
        st=r.snapshot('stream',True)
        assert st['bad_mbap']==3
        r.uart('stream')
    else:
        r.fault(1)
        st=series(r,'partial','manual',1,0,verify=False)
        assert st['failed']==1 and st['packets']==1
        r.fault(3)
        st=series(r,'off','burst',5,50,4,False)
        assert st['failed']==6 and st['packets']==1
        r.fault(0)
        st=series(r,'recover','manual',1,0)
        assert st['ok']==1
        r.fault(2)
        r.sender('full','burst',40,10,4)
        time.sleep(2.7)
        st=r.snapshot('full')
        assert st['overflow']>0 and st['selected']==st['done']+st['overflow']
        r.uart('full')
        r.fault(0)
        post=series(r,'drained','manual',1,0)
        assert post['ok']==st['ok']+1
        r.oc('reset_config srst_only srst_nogate connect_assert_srst; init; reset run; shutdown')
        time.sleep(3)
        st=series(r,'reset','manual',1,0,verify=False)
        assert st['no_key']==1 and st['packets']==0
        old=r.key
        r.key=None
        r.provision()
        assert old!=r.key
        st=series(r,'fresh','manual',1,0)
        assert st['ok']==1
    print('PASS',a.mode)
if __name__=='__main__': main()
