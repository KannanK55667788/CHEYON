#ifndef BATTERY_WIRE_H
#define BATTERY_WIRE_H
#include <stdint.h>
#include <arpa/inet.h>
#define BAT_PORT 8104
#define BAT_WORDS 6
#define BAT_MAGIC 0x56424131u
#define BAT_MEAS 1u
#define BAT_SOC 2u
typedef struct {uint32_t seq,mask;int ma;unsigned mv,soc10;} BatData;
static inline void bat_encode(uint32_t w[BAT_WORDS],const BatData *b){
 uint32_t a[BAT_WORDS]={BAT_MAGIC,b->seq,b->mask,(uint32_t)(b->ma+10000),b->mv,b->soc10};
 for(unsigned i=0;i<BAT_WORDS;i++)w[i]=htonl(a[i]);
}
static inline int bat_decode(BatData *b,const uint32_t w[BAT_WORDS]){
 uint32_t a[BAT_WORDS];for(unsigned i=0;i<BAT_WORDS;i++)a[i]=ntohl(w[i]);
 if(a[0]!=BAT_MAGIC||(a[2]&~3u)||((a[2]&BAT_SOC)&&!(a[2]&BAT_MEAS))||a[3]>20000||a[4]>32764||a[5]>1000)return -1;
 *b=(BatData){a[1],a[2],(int)a[3]-10000,a[4],a[5]};return 0;
}
#endif
