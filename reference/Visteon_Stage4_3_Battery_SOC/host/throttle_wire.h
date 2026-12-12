#ifndef THROTTLE_WIRE_H
#define THROTTLE_WIRE_H
#include <stdint.h>
#include <arpa/inet.h>
#define TH_PORT 8103
#define TH_MAGIC 0x56544831u
#define TH_WORDS 5
/* Same-host monotonic millisecond timestamps (wrap-safe). */
static inline uint32_t th_ms(double t){return (uint32_t)(uint64_t)(t*1000.0);}
static inline void th_encode(uint32_t *w,uint32_t seq,uint32_t ms,int ok,unsigned raw){
 w[0]=htonl(TH_MAGIC);w[1]=htonl(seq);w[2]=htonl(ms);w[3]=htonl(ok?1:0);w[4]=htonl(raw);
}
static inline int th_decode(const uint32_t *w,uint32_t ms,unsigned *raw){
 if(ntohl(w[0])!=TH_MAGIC || (uint32_t)(ms-ntohl(w[2]))>200u || ntohl(w[3])!=1 || ntohl(w[4])>255)return 0;
 *raw=ntohl(w[4]);return 1;
}
#endif
