#ifndef VEHICLE_WIRE_H
#define VEHICLE_WIRE_H
#include <stdint.h>
#include <arpa/inet.h>
#define VT_MAGIC 0x56544131u /* VTA1, analog diagnostic protocol */
#define VT_PORT 8100
#define VT_WORDS 9
#define VT_CUR 1u
#define VT_BUS 2u
#define VT_ADC0 4u
#define VT_FUEL 8u
#define VT_ACCEL 16u
#define VT_MASK 31u
/* Network-order words: magic, sequence, valid mask, signed mA encoded
 * as mA+10000, mV, ADC0, fuel, accelerator, reserved. No native structs. */
typedef struct {uint32_t seq,mask;int ma;unsigned mv,adc0,fuel,accel;} VTData;
static inline void vt_encode(uint32_t w[VT_WORDS],const VTData *v){
    uint32_t a[VT_WORDS]={VT_MAGIC,v->seq,v->mask,(uint32_t)(v->ma+10000),v->mv,v->adc0,v->fuel,v->accel,0};
    for(unsigned i=0;i<VT_WORDS;i++)w[i]=htonl(a[i]);
}
static inline int vt_decode(VTData *v,const uint32_t w[VT_WORDS]){
    uint32_t a[VT_WORDS];for(unsigned i=0;i<VT_WORDS;i++)a[i]=ntohl(w[i]);
    if(a[0]!=VT_MAGIC||(a[2]&~VT_MASK)||a[3]>20000||a[4]>32764||a[5]>255||a[6]>255||a[7]>255||a[8])return -1;
    *v=(VTData){a[1],a[2],(int)a[3]-10000,a[4],a[5],a[6],a[7]};return 0;
}
#endif
