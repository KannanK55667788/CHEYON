#ifndef GALAXY_LIVE_H
#define GALAXY_LIVE_H
#include "vehicle_wire.h"
#include "digital_wire.h"
#include "telemetry_display.h"
#include "horn_wire.h"
static int digital_fd=-1,digital_seen;
static DGData digital_data;
static double digital_at;
static DisplayRpm rpm_cache;
#define display_rpm (rpm_cache.value)
static int display_rpm_valid(void){return dr_valid(&rpm_cache,now());}
static int display_rpm_held(void){double t=now();return dr_held(&rpm_cache,t,digital_seen&&t-digital_at<=.75&&(digital_data.mask&DG_RPM));}
static int live_mode,live_fd=-1,live_seen;
static VTData live_data;
static double live_at;
static int open_telemetry(unsigned port){
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(port);
    inet_pton(AF_INET,port==HORN_PORT?"192.168.101.2":"127.0.0.1",&a.sin_addr);
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return -1;
    if(bind(fd,(struct sockaddr*)&a,sizeof(a))<0||nonblock(fd)<0){int e=errno;close(fd);errno=e;return -1;}
    return fd;
}
/* Standalone fanout owns original ports 8100/8102. */
static int live_open(void){return open_telemetry(18100);}
static int horn_fd=-1,horn_state;
static double horn_at=-100,horn_retry=-100;
static int horn_active(void){return horn_state&&now()-horn_at<=1.0;}
static void horn_poll(void){
    double t=now();if(horn_fd<0&&t-horn_retry>=1){horn_retry=t;horn_fd=open_telemetry(HORN_PORT);}
    if(horn_fd<0)return;
    for(int i=0;i<32;i++){union{uint32_t w[2];unsigned char b[9];}p;struct sockaddr_in peer={0};socklen_t len=sizeof peer;
        ssize_t n=recvfrom(horn_fd,p.b,sizeof p.b,0,(struct sockaddr*)&peer,&len);if(n<0){if(errno==EINTR)continue;break;}
        if(n!=8||peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr("192.168.101.1"))continue;
        int v=horn_decode(p.w);if(v>=0){horn_state=v;horn_at=t;}
    }
}
static unsigned digital_mask(void){return digital_seen&&now()-digital_at<=.75?digital_data.mask:0;}
static void digital_poll(void){
    if(digital_fd<0)return;
    for(int i=0;i<16;i++){
        union {uint32_t w[DG_WORDS];unsigned char bytes[DG_WORDS*4+1];} p;
        struct sockaddr_in peer={0};socklen_t plen=sizeof(peer);
        ssize_t n=recvfrom(digital_fd,p.bytes,sizeof(p.bytes),0,(struct sockaddr*)&peer,&plen);
        if(n<0){if(errno==EINTR)continue;break;}
        if(n!=DG_WORDS*4||peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr("127.0.0.1"))continue;
        DGData d;if(dg_decode(&d,p.w))continue;digital_data=d;digital_at=now();dr_update(&rpm_cache,digital_at,!!(d.mask&DG_RPM),d.rpm);digital_seen=1;
    }
}
static unsigned live_mask(void){return live_seen&&now()-live_at<=2.5?live_data.mask:0;}
static void live_poll(void){
    if(live_fd<0)return;
    /* Bound per-frame work; extra byte detects oversize datagrams. */
    for(int i=0;i<16;i++){
        union {uint32_t w[VT_WORDS];unsigned char bytes[VT_WORDS*4+1];} packet;
        struct sockaddr_in peer={0};socklen_t plen=sizeof(peer);
        ssize_t n=recvfrom(live_fd,packet.bytes,sizeof(packet.bytes),0,(struct sockaddr*)&peer,&plen);
        if(n<0){if(errno==EINTR)continue;break;}
        if(n!=VT_WORDS*4||peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr("127.0.0.1"))continue;
        VTData v;if(vt_decode(&v,packet.w))continue;
        live_data=v;live_at=now();live_seen=1;
    }
}
#endif
