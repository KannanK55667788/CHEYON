#ifndef GALAXY_LIVE_H
#define GALAXY_LIVE_H
#include "vehicle_wire.h"
#include "digital_wire.h"
static int digital_fd=-1,digital_seen;
static DGData digital_data;
static double digital_at;
static int live_mode,live_fd=-1,live_seen;
static VTData live_data;
static double live_at;
static int open_telemetry(unsigned port){
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(port);
    inet_pton(AF_INET,"192.168.101.2",&a.sin_addr);
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return -1;
    if(bind(fd,(struct sockaddr*)&a,sizeof(a))<0||nonblock(fd)<0){int e=errno;close(fd);errno=e;return -1;}
    return fd;
}
/* Best-effort mirror: no new receiver, no changes to render or motor. */
static unsigned mirror_fail;
static void mirror_packet(int fd,unsigned port,const void *data,size_t len){
    struct sockaddr_in dest={0};dest.sin_family=AF_INET;dest.sin_port=htons(port);
    dest.sin_addr.s_addr=inet_addr("192.168.101.1");
    if(sendto(fd,data,len,0,(struct sockaddr*)&dest,sizeof(dest))!=(ssize_t)len)mirror_fail++;
}
static int live_open(void){return open_telemetry(VT_PORT);}
static unsigned digital_mask(void){return digital_seen&&now()-digital_at<=.75?digital_data.mask:0;}
static void digital_poll(void){
    if(digital_fd<0)return;
    for(int i=0;i<16;i++){
        union {uint32_t w[DG_WORDS];unsigned char bytes[DG_WORDS*4+1];} p;
        struct sockaddr_in peer={0};socklen_t plen=sizeof(peer);
        ssize_t n=recvfrom(digital_fd,p.bytes,sizeof(p.bytes),0,(struct sockaddr*)&peer,&plen);
        if(n<0){if(errno==EINTR)continue;break;}
        if(n!=DG_WORDS*4||peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr("192.168.101.1"))continue;
        DGData d;if(dg_decode(&d,p.w))continue;digital_data=d;digital_at=now();digital_seen=1;mirror_packet(digital_fd,8112,p.bytes,(size_t)n);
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
        if(n!=VT_WORDS*4||peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr("192.168.101.1"))continue;
        VTData v;if(vt_decode(&v,packet.w))continue;
        live_data=v;live_at=now();live_seen=1;mirror_packet(live_fd,8110,packet.bytes,(size_t)n);
    }
}
#endif
