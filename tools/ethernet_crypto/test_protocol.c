#include "protocol.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#ifndef CCM_BENCH
#include "ascon128.h"
#else
#include "aes.h"
#include "modes.h"
#endif
int main(void)
{
    uint8_t key[16],other[16]={0},p[FRAME_MAX]={0},m[MSG_MAX],out[FRAME_MAX],pkt[32];
    for (unsigned i=0;i<16;i++) key[i]=i;
#ifndef CCM_BENCH
    // lightweight-crypto/test/kat/ASCON-128a.txt Count=1
    const uint8_t expected[]={0x7a,0x83,0x4e,0x6f,0x09,0x21,0x09,0x57,
                             0x06,0x7b,0x10,0xfd,0x83,0x1f,0x00,0x78};
    unsigned long long size;
    assert(!ascon128a_aead_encrypt(m,&size,p,0,p,0,NULL,key,key));
    assert(size==16 && !memcmp(m,expected,16));
#else
    // RFC 3610 packet vector 1 (also in cifra/src/testmodes.c).
    cf_aes_context ctx;
    uint8_t k[16],nonce[]={0,0,0,3,2,1,0,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5};
    for (unsigned i=0;i<16;i++) k[i]=0xc0+i;
    for (unsigned i=0;i<31;i++) p[i]=i;
    cf_aes_init(&ctx,k,16);
    cf_ccm_encrypt(&cf_aes,&ctx,p+8,23,2,p,8,nonce,13,m,m+23,8);
    const uint8_t expected[]={0x58,0x8c,0x97,0x9a,0x61,0xc6,0x63,0xd2,0xf0,0x66,0xd0,
        0xc2,0xc0,0xf9,0x89,0x80,0x6d,0x5f,0x6b,0x61,0xda,0xc3,0x84,0x17,0xe8,
        0xd1,0x2c,0xfd,0xf9,0x26,0xe0};
    assert(!memcmp(m,expected,sizeof expected));
    memset(p,0,sizeof p);
#endif
    uint8_t ip[]={192,168,1,123};
    uint32_t tid;
    put16(p+12,0x800); p[14]=0x45; put16(p+16,52); p[23]=6;
    memcpy(p+30,ip,4); put16(p+36,502); p[46]=0x50;
    assert(select_frame(p,66,ip,502,&tid)==MATCH);
    assert(select_frame(p,65,ip,502,&tid)==INVALID);
    assert(select_frame(p,66,ip,503,&tid)==SKIP);
    put16(p+16,40);
    assert(select_frame(p,66,ip,502,&tid)==SKIP);
    p[46]=0x40;
    assert(select_frame(p,66,ip,502,&tid)==INVALID);
    p[20]=0x20;
    assert(select_frame(p,66,ip,502,&tid)==FRAGMENT);
    p[14]=0x44;
    assert(select_frame(p,66,ip,502,&tid)==INVALID);
    assert(select_frame(p,1515,ip,502,&tid)==LARGE);
    put16(p+12,0x8100);
    assert(select_frame(p,66,ip,502,&tid)==VLAN);
    assert(!seal_frame(key,0,p,66,m) && !seal_frame(key,1,p,1515,m));
    const unsigned lens[]={14,23,24,25,66,78,536,1500,1514};
    for (unsigned j=0;j<sizeof lens/sizeof *lens;j++) {
        unsigned n=lens[j], total=n+24;
        for (unsigned i=0;i<n;i++) p[i]=i;
        assert(seal_frame(key,j+1,p,n,m));
        assert(open_frame(key,m,total,out) && !memcmp(p,out,n));
        memset(out,0x55,n);
        assert(!open_frame(other,m,total,out));
        unsigned pos[]={0,1,3,7,8,total-1};
        for (unsigned i=0;i<6;i++) {
            m[pos[i]]^=1;
            assert(!open_frame(key,m,total,out) && out[0]==0x55);
            m[pos[i]]^=1;
        }
        unsigned count=(total+23)/24;
        for (unsigned i=0;i<count;i++) {
            assert(fragment(m,total,i,pkt));
            assert(pkt[4]==i && pkt[5]==count && pkt[6]<=24);
            assert(!memcmp(pkt+8,m+24*i,pkt[6]));
            for (int z=8+pkt[6];z<32;z++) assert(!pkt[z]);
            assert(fwrite(pkt,1,32,stdout)==32);
        }
        assert(!fragment(m,total,count,pkt));
    }
    uint8_t q[]={0,1,0,0,0,6,1,3,0,0,0,125};
    assert(fc03(q,12,out)==259 && be16(out+257)==124);
    q[9]=1; assert(fc03(q,12,out)==9 && out[8]==2);
    q[11]=0; assert(fc03(q,12,out)==9 && out[8]==3);
    q[7]=6; assert(fc03(q,12,out)==9 && out[8]==1);
    q[3]=1; assert(!fc03(q,12,out));
    return 0;
}
