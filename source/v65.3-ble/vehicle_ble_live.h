#ifndef VEHICLE_BLE_LIVE_H
#define VEHICLE_BLE_LIVE_H
/* Read-only telemetry from GALAXY's existing validated analog/digital mirrors.
 * Wire format v1: version, validity bits, gear, fuel %, SOC %, ADC0 raw,
 * speed (0.01 km/h), RPM, bus mV, signed mA, cumulative pulses, read seq.
 * All multi-byte fields little endian. SOC slot is a bench-only potentiometer percentage derived from valid ADC0. */
#include "vehicle_wire.h"
#include "digital_wire.h"
#define PHONE_TELEMETRY_PORT 8114
#define PHONE_TELEMETRY_LOCAL "192.168.101.1"
#define PHONE_TELEMETRY_PEER "192.168.101.2"
#define PH_FUEL 1u
#define PH_RPM 2u
#define PH_GEAR 4u
#define PH_BUS 8u
#define PH_CUR 16u
#define PH_PULSES 32u
#define PH_SOC 64u
#define PH_ADC0 128u
static int phone_fd=-1, phone_a_seen, phone_d_seen;
static VTData phone_a;
static DGData phone_d;
static uint64_t phone_a_at,phone_d_at;
static uint16_t phone_read_seq;
static uint8_t phone_packet[20]={1};
static void phone_put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void phone_put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static int phone_open(void){
    struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET;a.sin_port=htons(PHONE_TELEMETRY_PORT);a.sin_addr.s_addr=inet_addr(PHONE_TELEMETRY_LOCAL);
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return 0;
    int f=fcntl(fd,F_GETFL,0);
    if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof(a))<0){int e=errno;close(fd);errno=e;return 0;}
    phone_fd=fd;return 1;
}
/* Source sequence validation within a fresh session; reset only after expiry. */
static int phone_newer(uint32_t s,uint32_t prev){uint32_t d=s-prev;return d&&d<0x80000000u;}
static void phone_ingest(const uint32_t *w,size_t len,uint64_t t){
    if(len==VT_WORDS*4){VTData v;if(vt_decode(&v,w))return;
        if(phone_a_seen&&t-phone_a_at<=2500&&!phone_newer(v.seq,phone_a.seq))return;
        phone_a=v;phone_a_at=t;phone_a_seen=1;
    }else if(len==DG_WORDS*4){DGData d;if(dg_decode(&d,w))return;
        if(phone_d_seen&&t-phone_d_at<=750&&!phone_newer(d.seq,phone_d.seq))return;
        phone_d=d;phone_d_at=t;phone_d_seen=1;
    }
}
static void phone_poll(void){
    if(phone_fd<0)return;
    for(unsigned i=0;i<128;i++){
        if(!uart_rx_pump())return;
        union{uint32_t w[VT_WORDS];uint8_t b[VT_WORDS*4+1];}p;
        struct sockaddr_in peer={0};socklen_t pl=sizeof(peer);
        ssize_t n=recvfrom(phone_fd,p.b,sizeof(p.b),0,(struct sockaddr*)&peer,&pl);
        if(n<0){if(errno==EINTR)continue;return;}
        if(peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr(PHONE_TELEMETRY_PEER))continue;
        phone_ingest(p.w,(size_t)n,now_ms());
    }
    /* Backlog or flood: do not mark potentially delayed data fresh. */
    phone_a_seen=phone_d_seen=0;
}
static void phone_encode(uint64_t t){
    unsigned a=phone_a_seen&&t-phone_a_at<=2500?phone_a.mask:0;
    unsigned d=phone_d_seen&&t-phone_d_at<=750?phone_d.mask:0;
    memset(phone_packet,0,sizeof(phone_packet));phone_packet[0]=1;
    if(a&VT_FUEL){phone_packet[1]|=PH_FUEL;phone_packet[3]=(uint8_t)((phone_a.fuel*100u+127u)/255u);}
    if(a&VT_ADC0){phone_packet[1]|=PH_ADC0|PH_SOC;phone_packet[5]=(uint8_t)phone_a.adc0;phone_packet[4]=(uint8_t)((phone_a.adc0*100u+127u)/255u);}
    if(a&VT_BUS){phone_packet[1]|=PH_BUS;phone_put16(phone_packet+10,(uint16_t)phone_a.mv);}
    if(a&VT_CUR){phone_packet[1]|=PH_CUR;phone_put16(phone_packet+12,(uint16_t)(int16_t)phone_a.ma);}
    if(d&DG_GEAR){phone_packet[1]|=PH_GEAR;phone_packet[2]=(uint8_t)phone_d.gear;}
    if(d&DG_RPM){phone_packet[1]|=PH_RPM;phone_put16(phone_packet+6,(uint16_t)(dg_speed(phone_d.rpm)*100.0+0.5));phone_put16(phone_packet+8,(uint16_t)phone_d.rpm);}
    if(d&DG_PULSES){phone_packet[1]|=PH_PULSES;phone_put32(phone_packet+14,phone_d.pulses);}
    phone_put16(phone_packet+18,++phone_read_seq);
}
#endif
