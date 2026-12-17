#include "protocol.h"
#include <string.h>
#ifdef CCM_BENCH
#include "aes.h"
#include "modes.h"
#define VERSION 2
#else
#include "ascon128.h"
#define VERSION 1
#endif

enum filter_result select_frame(const uint8_t *h,size_t len,const uint8_t ip[4],
                                unsigned port,uint32_t *tid)
{
    *tid=UINT32_MAX;
    if (len<14) return INVALID;
    unsigned type=be16(h+12);
    if (type==0x8100 || type==0x88a8 || type==0x9100) return VLAN;
    if (type!=0x0800) return SKIP;
    if (len>FRAME_MAX) return LARGE;
    const uint8_t *p=h+14;
    if (len<34 || p[0]>>4!=4) return INVALID;
    unsigned ihl=(p[0]&15)*4, total=be16(p+2);
    if (ihl<20 || total<ihl || total>len-14) return INVALID;
    if (memcmp(p+16,ip,4) || p[9]!=6) return SKIP;
    if (be16(p+6)&0x3fff) return FRAGMENT;
    if (total<ihl+20) return INVALID;
    const uint8_t *tcp=p+ihl;
    unsigned off=(tcp[12]>>4)*4;
    if (off<20 || off>total-ihl) return INVALID;
    unsigned data=total-ihl-off;
    if (be16(tcp+2)!=port || !data) return SKIP;
    // Only a hint for a self-contained FC03 ADU. Stream parsing is independent.
    if (data==12 && ihl+off+12<=120 && !be16(tcp+off+2) &&
        be16(tcp+off+4)==6 && tcp[off+7]==3) *tid=be16(tcp+off);
    return MATCH;
}

static void nonce_for(uint8_t n[16],const uint8_t *m)
{
    memset(n,0,16);
    memcpy(n+11,m+1,5);
}

bool seal_frame(const uint8_t key[16],uint32_t id,const uint8_t *frame,size_t len,uint8_t *m)
{
    if (!id || len<14 || len>FRAME_MAX) return false;
    m[0]=VERSION;
    m[1]=SOURCE;
    put16(m+2,id>>16);
    put16(m+4,id);
    put16(m+6,len);
    uint8_t n[16];
    nonce_for(n,m);
#ifdef CCM_BENCH
    cf_aes_context ctx;
    cf_aes_init(&ctx,key,16);
    cf_ccm_encrypt(&cf_aes,&ctx,frame,len,2,m,AAD,n+3,13,m+AAD,m+AAD+len,TAG);
    return true;
#else
    unsigned long long written;
    return !ascon128a_aead_encrypt(m+AAD,&written,frame,len,m,AAD,NULL,n,key)
        && written==len+TAG;
#endif
}

bool open_frame(const uint8_t key[16],const uint8_t *m,size_t len,uint8_t *frame)
{
    if (len<AAD+TAG+14 || len>MSG_MAX || m[0]!=VERSION || m[1]!=SOURCE ||
        !(be16(m+2)|be16(m+4)) || be16(m+6)!=len-AAD-TAG) return false;
    uint8_t n[16], tmp[FRAME_MAX];
    nonce_for(n,m);
#ifdef CCM_BENCH
    cf_aes_context ctx;
    cf_aes_init(&ctx,key,16);
    if (cf_ccm_decrypt(&cf_aes,&ctx,m+AAD,len-AAD-TAG,2,m,AAD,n+3,13,
                       m+len-TAG,TAG,tmp)) return false;
#else
    unsigned long long written;
    if (ascon128a_aead_decrypt(tmp,&written,NULL,m+AAD,len-AAD,m,AAD,n,key)
        || written!=len-AAD-TAG) return false;
#endif
    memcpy(frame,tmp,len-AAD-TAG);
    return true;
}

bool fragment(const uint8_t *msg,size_t len,unsigned index,uint8_t pkt[32])
{
    if (len<AAD+TAG+14 || len>MSG_MAX || index>=(len+CHUNK-1)/CHUNK) return false;
    size_t bytes=len-index*CHUNK;
    if (bytes>CHUNK) bytes=CHUNK;
    memset(pkt,0,32);
    memcpy(pkt,msg+2,4);
    pkt[4]=index;
    pkt[5]=(len+CHUNK-1)/CHUNK;
    pkt[6]=bytes;
    pkt[7]=VERSION;
    memcpy(pkt+8,msg+index*CHUNK,bytes);
    return true;
}

size_t fc03(const uint8_t *q,size_t n,uint8_t *r)
{
    if (n<8 || n>260 || be16(q+2) || be16(q+4)!=n-6) return 0;
    memcpy(r,q,8);
    unsigned ex=0;
    if (q[6]!=1) ex=11;
    else if (q[7]!=3) ex=1;
    else if (n!=12) ex=3;
    else {
        unsigned addr=be16(q+8), count=be16(q+10);
        if (!count || count>125) ex=3;
        else if (addr+count>125) ex=2;
        else {
            put16(r+4,3+2*count);
            r[8]=2*count;
            for (unsigned i=0;i<count;i++) put16(r+9+i*2,addr+i);
            return 9+2*count;
        }
    }
    put16(r+4,3);
    r[7]|=0x80;
    r[8]=ex;
    return 9;
}
