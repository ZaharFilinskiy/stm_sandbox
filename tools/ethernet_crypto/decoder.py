"""Independent lab decoder of competition Ascon-128a v1.2. No device key on disk."""
import hmac
import struct
import time

MASK=(1<<64)-1
def permute(s, rounds):
    def rot(x,b):
        return (x>>b)|((x<<(64-b))&MASK)
    for r in range(12-rounds,12):
        s[2]^=0xf0-15*r
        s[0]^=s[4]
        s[4]^=s[3]
        s[2]^=s[1]
        a=[s[i]^(~s[(i+1)%5]&s[(i+2)%5]) for i in range(5)]
        a[1]^=a[0]
        a[0]^=a[4]
        a[3]^=a[2]
        a[2]^=MASK
        for i,(x,y) in enumerate(((19,28),(61,39),(1,6),(10,17),(7,41))):
            s[i]=a[i]^rot(a[i],x)^rot(a[i],y)

def decrypt(key,nonce,aad,ct):
    if len(key)!=16 or len(nonce)!=16 or len(ct)<16:
        raise ValueError('length')
    k=list(struct.unpack('>QQ',key))
    s=[0x80800c0800000000,*k,*struct.unpack('>QQ',nonce)]
    permute(s,12)
    s[3]^=k[0]
    s[4]^=k[1]
    if aad:
        padded=aad+b'\x80'+bytes(15-len(aad)%16)
        for a,b in struct.iter_unpack('>QQ',padded):
            s[0]^=a
            s[1]^=b
            permute(s,8)
    s[4]^=1
    plain=bytearray()
    for pos in range(0,len(ct)-15,16):
        part=ct[:-16][pos:pos+16]
        rate=bytearray(struct.pack('>QQ',*s[:2]))
        plain.extend(x^y for x,y in zip(part,rate))
        rate[:len(part)]=part
        if len(part)<16:
            rate[len(part)]^=128
        s[:2]=struct.unpack('>QQ',rate)
        if len(part)==16:
            permute(s,8)
    s[2]^=k[0]
    s[3]^=k[1]
    permute(s,12)
    if not hmac.compare_digest(ct[-16:],struct.pack('>QQ',s[3]^k[0],s[4]^k[1])):
        raise ValueError('tag')
    return bytes(plain)

class Receiver:
    """One in-flight message per session, strict increasing authenticated IDs."""
    def __init__(self,key):
        self.key=key
        self.last=0
        self.parts={}
        self.until=0

    def feed(self,pkt,now=None):
        if now is None: now=time.monotonic()
        if now>=self.until:
            self.parts.clear()
        if len(pkt)!=32: raise ValueError('packet')
        seq,i,count,n,v=struct.unpack('>IBBBB',pkt[:8])
        if (v!=1 or seq<=self.last or not 2<=count<=65 or i>=count or
            not 1<=n<=24 or (i+1<count and n!=24) or any(pkt[8+n:])):
            raise ValueError('fragment or replay')
        if not self.parts:
            self.seq,self.count,self.until=seq,count,now+1
        if (seq,count)!=(self.seq,self.count) or i in self.parts:
            raise ValueError('conflict or duplicate')
        self.parts[i]=pkt[8:8+n]
        if len(self.parts)!=count:return None
        m=b''.join(self.parts[j] for j in range(count))
        self.parts.clear()
        if m[:6]!=struct.pack('>BBI',1,1,seq) or not 38<=len(m)<=1538 or int.from_bytes(m[6:8],'big')!=len(m)-24:
            raise ValueError('header')
        result=decrypt(self.key,bytes(11)+m[1:6],m[:8],m[8:])
        self.last=seq
        return result
