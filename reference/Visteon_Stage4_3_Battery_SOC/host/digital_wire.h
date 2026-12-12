#ifndef DIGITAL_WIRE_H
#define DIGITAL_WIRE_H
#include <stdint.h>
#include <arpa/inet.h>
#define DG_PORT 8102
#define DG_WORDS 7
#define DG_MAGIC 0x56444731u
#define DG_GEAR 1u
#define DG_RPM 2u
#define DG_PULSES 4u
#define DG_MASK 7u
#define DG_MAX_RPM 6000u
#define WHEEL_DIAM_M .075
#define DG_PI 3.14159265358979323846
typedef struct {uint32_t seq,mask,gear,rpm,pulses;} DGData;
static inline double dg_speed(unsigned rpm){return rpm*DG_PI*WHEEL_DIAM_M*60.0/1000.0;}
static inline void dg_encode(uint32_t w[DG_WORDS],const DGData *d){uint32_t a[DG_WORDS]={DG_MAGIC,d->seq,d->mask,d->gear,d->rpm,d->pulses,0};for(unsigned i=0;i<DG_WORDS;i++)w[i]=htonl(a[i]);}
static inline int dg_decode(DGData *d,const uint32_t w[DG_WORDS]){uint32_t a[DG_WORDS];for(unsigned i=0;i<DG_WORDS;i++)a[i]=ntohl(w[i]);if(a[0]!=DG_MAGIC||(a[2]&~DG_MASK)||a[3]>3||a[4]>DG_MAX_RPM||a[6])return -1;*d=(DGData){a[1],a[2],a[3],a[4],a[5]};return 0;}
#endif
