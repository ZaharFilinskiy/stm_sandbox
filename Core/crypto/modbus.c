// Raw API, called exclusively by lwipProc. Hold the advertised window closed
// for queued bytes until the corresponding reply has been copied by tcp_write.
#include "bridge.h"
#include "protocol.h"
#include "lwip/tcp.h"
#include <string.h>
#if !LWIP_TCP || !NO_SYS
#error Requires lwIP TCP raw API in NO_SYS mode
#endif
struct stream {
    struct tcp_pcb *pcb;
    size_t used;
    uint8_t bytes[TCP_WND];
    bool fin;
};
static struct stream clients[2];

static void lost(void *arg,err_t err)
{
    (void)err;
    ((struct stream *)arg)->pcb=NULL;
}

static err_t close_stream(struct stream *s,bool aborting)
{
    struct tcp_pcb *p=s->pcb;
    s->pcb=NULL;
    tcp_arg(p,NULL);
    tcp_recv(p,NULL);
    tcp_err(p,NULL);
    tcp_sent(p,NULL);
    tcp_poll(p,NULL,0);
    if (!aborting && tcp_close(p)==ERR_OK) return ERR_OK;
    tcp_abort(p);
    return ERR_ABRT;
}

static err_t pump(struct stream *s)
{
    uint8_t reply[260];
    while (s->used>=6) {
        size_t n=6+be16(s->bytes+4);
        if (be16(s->bytes+2) || n<8 || n>260) {
            ++ec_stats.bad_mbap;
            return close_stream(s,true);
        }
        if (s->used<n) break;
        size_t len=fc03(s->bytes,n,reply);
        // Batch coalesced replies into a single TCP pbuf. The ETH driver
        // can submit at most ETH_TX_DESC_CNT buffers per frame.
        u8_t flags=TCP_WRITE_FLAG_COPY;
        if (s->used>n) flags|=TCP_WRITE_FLAG_MORE;
        err_t e=tcp_write(s->pcb,reply,len,flags);
        if (e==ERR_MEM) {
            tcp_output(s->pcb);
            return ERR_OK; // sent/poll will retry this complete ADU
        }
        if (e!=ERR_OK) return close_stream(s,true);
        ++ec_stats.adu;
        s->used-=n;
        memmove(s->bytes,s->bytes+n,s->used);
        tcp_recved(s->pcb,n);
    }
    tcp_output(s->pcb);
    if (s->fin) {
        if (s->used) ++ec_stats.bad_mbap;
        return close_stream(s,false);
    }
    return ERR_OK;
}
static err_t sent(void *arg,struct tcp_pcb *p,u16_t n)
{
    (void)p; (void)n;
    return pump(arg);
}
static err_t poll_stream(void *arg,struct tcp_pcb *p)
{
    (void)p;
    return pump(arg);
}
static err_t receive(void *arg,struct tcp_pcb *pcb,struct pbuf *p,err_t err)
{
    (void)pcb;
    struct stream *s=arg;
    if (!p) s->fin=true;
    else {
        size_t n=p->tot_len;
        bool valid=err==ERR_OK && n<=sizeof s->bytes-s->used &&
            pbuf_copy_partial(p,s->bytes+s->used,n,0)==n;
        pbuf_free(p);
        if (!valid) return close_stream(s,true);
        s->used+=n;
    }
    return pump(s);
}
static err_t accept_client(void *arg,struct tcp_pcb *pcb,err_t e)
{
    (void)arg;
    if (!pcb || e!=ERR_OK) return ERR_MEM;
    for (unsigned i=0;i<2;i++) {
        struct stream *s=&clients[i];
        if (s->pcb) continue;
        s->pcb=pcb;
        s->used=0;
        s->fin=false;
        ++ec_stats.connections;
        tcp_nagle_disable(pcb);
        tcp_arg(pcb,s);
        tcp_recv(pcb,receive);
        tcp_err(pcb,lost);
        tcp_sent(pcb,sent);
        tcp_poll(pcb,poll_stream,2);
        return ERR_OK;
    }
    return ERR_MEM;
}
bool modbus_start(void)
{
    struct tcp_pcb *p=tcp_new_ip_type(IPADDR_TYPE_V4);
    if (!p) return false;
    if (tcp_bind(p,IP_ADDR_ANY,MB_PORT)==ERR_OK) {
        struct tcp_pcb *listener=tcp_listen(p);
        if (listener) {
            tcp_accept(listener,accept_client);
            return true;
        }
    }
    tcp_close(p);
    return false;
}
