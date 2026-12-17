from decoder import Receiver,decrypt
from pathlib import Path
import sys
key=bytes(range(16))
def reject(call):
    try:call()
    except ValueError:return
    raise AssertionError('accepted invalid input')
assert decrypt(key,key,b'',bytes.fromhex('7A834E6F09210957067B10FD831F0078'))==b''
r=Receiver(key)
with Path(sys.argv[1]).open('rb') as f:
    for n in (14,23,24,25,66,78,536,1500,1514):
        packets=[f.read(32) for _ in range((n+47)//24)]
        for p in reversed(packets):plain=r.feed(p)
        assert plain==bytes(i%256 for i in range(n))
        reject(lambda:r.feed(p))
        s=Receiver(key)
        assert s.feed(packets[0],0) is None
        reject(lambda:s.feed(packets[0],0.1))
        for p in packets[1:]:assert s.feed(p,2) is None
        for i in [0,4,5,6,7,8,10,15,16]:
            altered=bytearray(packets[0])
            altered[i]^=1
            def run():
                s=Receiver(key)
                for p in [altered]+packets[1:]:s.feed(p)
            reject(run)
    assert f.read()==b''
print('PASS Ascon-128a KAT, filters, FC03, 9 L2 sizes, tamper, replay, duplicate, timeout, reorder')
kat=Path(__file__).resolve().parents[3]/'crypto_lib/lightweight-crypto/lightweight-crypto/test/kat/ASCON-128a.txt'
vectors=kat.read_text().strip().split('\n\n')
for block in vectors:
    fields={k.strip():v.strip() for k,v in [l.split('=',1) for l in block.splitlines()]}
    v=[bytes.fromhex(fields[k]) for k in ('Key','Nonce','AD','CT','PT')]
    assert decrypt(*v[:4])==v[4]
print('PASS independent decoder KAT vectors:',len(vectors))
