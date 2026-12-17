"""Drain SystemView ring over SWD. Validate publication and overwrite limits."""
import struct,threading,time,contextlib
from concurrent.futures import ThreadPoolExecutor

@contextlib.contextmanager
def record(r,label):
    d=r.out/label
    system=b'Zephyr' if 'zephyr.elf'==r.elf.name else b'FreeRTOS'
    d.mkdir()
    addr,size=r.sym['sv_data']
    cap=size-8
    command=r.sym['sv_request'][0]
    r.sym['head']=(addr,8)
    def setmode(n):
        r.access(cmd=f'mww {command} {n}; ')
        assert r.access(['sv_request'])['sv_request']==bytes(4)
    setmode(1)
    stop=threading.Event()
    def drain():
        buf=bytearray()
        with (d/'drain.csv').open('x') as log:
            print('start,end,after',file=log)
            while True:
                last=stop.is_set()
                end,origin=struct.unpack('<II',r.access(['head'])['head'])
                start=len(buf)
                assert start<=end<=start+cap,(start,end)
                if end>start:
                    pos=start%cap
                    first=min(cap-pos,end-start)
                    r.sym['tail']=(addr+8+pos,first)
                    r.sym['wrap']=(addr+8,end-start-first)
                    names=['tail']+(['wrap'] if end-start>first else [])+['head']
                    data=r.access(names)
                    after=struct.unpack_from('<I',data['head'])[0]
                    print(start,end,after,sep=",",file=log,flush=True)
                    assert after-start<cap,(start,end,after)
                    buf.extend(data['tail']+data.get('wrap',b''))
                if last:break
                stop.wait(.55)
        assert buf[:10]==bytes(10) and len(buf)>100
        (d/'trace.ram').write_bytes(struct.pack('<III',len(buf),0,origin)+buf)
        (d/'trace.SVDat').write_bytes(b';\n; Title       STM32H755 '+system+b' '+label.encode()+b'\n;\n'+buf[10:])
        print(label,'bytes before stop',len(buf))
    with ThreadPoolExecutor(1) as pool:
        future=pool.submit(drain)
        try:yield
        finally:
            stop.set()
            future.result()
            setmode(2)
            end,origin=struct.unpack('<II',r.access(['head'])['head'])
            file=d/'trace.ram'
            old=file.read_bytes()[12:]
            assert len(old)<=end<len(old)+cap
            data=r.access(['sv_data'])['sv_data'][8:]
            buf=old+(data+data)[len(old)%cap:len(old)%cap+end-len(old)]
            file.write_bytes(struct.pack('<III',len(buf),0,origin)+buf)
            (d/'trace.SVDat').write_bytes(b';\n; Title       STM32H755 '+system+b' '+label.encode()+b'\n;\n'+buf[10:])
