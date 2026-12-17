#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
enum { FRAME_MAX=1514, AAD=8, TAG=16, MSG_MAX=FRAME_MAX+AAD+TAG,
       CHUNK=24, FRAG_MAX=(MSG_MAX+CHUNK-1)/CHUNK, SOURCE=1 };
enum filter_result { SKIP, MATCH, VLAN, FRAGMENT, LARGE, INVALID };
static inline unsigned be16(const uint8_t *p) { return p[0]*256u+p[1]; }
static inline void put16(uint8_t *p,unsigned v) { p[0]=v>>8; p[1]=v; }
// head contains min(L2 size, 134) bytes. IPv4 and TCP can each have 60-byte headers.
enum filter_result select_frame(const uint8_t *head, size_t len,
                                const uint8_t ip[4], unsigned port, uint32_t *tid);
bool seal_frame(const uint8_t key[16],uint32_t id,const uint8_t *frame,size_t len,uint8_t *msg);
bool open_frame(const uint8_t key[16],const uint8_t *msg,size_t len,uint8_t *frame);
bool fragment(const uint8_t *msg,size_t len,unsigned index,uint8_t packet[32]);
size_t fc03(const uint8_t *request,size_t n,uint8_t *reply);
