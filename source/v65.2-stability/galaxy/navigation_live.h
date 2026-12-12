#ifndef VISTEON_NAVIGATION_LIVE_H
#define VISTEON_NAVIGATION_LIVE_H
/* V48 wire protocol; single owner (UI thread), no blocking waits. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define VN_PORT 5106
#define VN_STALE 3.0
#ifndef VN_LOCAL
#error Define VN_LOCAL and VN_PEER before including navigation_live.h
#endif
typedef struct { uint8_t state, maneuver; uint32_t seq, turn, trip, eta; } VNData;
static VNData vn_data;
static int vn_fd=-1, vn_seen=0;
static double vn_at, vn_retry=-100;
static double vn_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static uint32_t vn_le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int vn_decode(VNData *d,const uint8_t *p,size_t n){
    if(n!=20||p[0]!=1||p[1]>3||p[2]>8||p[3]||(p[1]==1&&!p[2]))return 0;
    VNData x={p[1],p[2],vn_le32(p+4),vn_le32(p+8),vn_le32(p+12),vn_le32(p+16)};
    if(x.turn>10000000U||x.trip>10000000U||x.eta>604800U)return 0;
    *d=x;return 1;
}
static int vn_fresh(void){return vn_seen&&vn_now()-vn_at<VN_STALE;}
static int vn_accept(const VNData *d,double t){
    /* V48 restarts after 5 s; allow new sequence epoch after 3 s silence.
       Within one fresh interval discard duplicates and reordered packets. */
    uint32_t delta=d->seq-vn_data.seq;
    if(vn_seen&&t-vn_at<VN_STALE&&(delta==0||delta>=0x80000000U))return 0;
    vn_data=*d;vn_seen=1;vn_at=t;return 1;
}
static int vn_open(void){
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return -1;
    struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET;a.sin_port=htons(VN_PORT);a.sin_addr.s_addr=inet_addr(VN_LOCAL);
    int f=fcntl(fd,F_GETFL,0);
    if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof(a))<0){int e=errno;close(fd);errno=e;return -1;}
    return fd;
}
static void vn_poll(void){
    double t=vn_now();
    if(vn_fd<0&&t-vn_retry>=2){vn_retry=t;vn_fd=vn_open();if(vn_fd<0)perror("NAV_BIND");else{puts("NAV_UI_READY UDP 5106");fflush(stdout);}}
    if(vn_fd>=0)for(int i=0;i<16;i++){
        uint8_t p[21];struct sockaddr_in peer={0};socklen_t pl=sizeof(peer);
        ssize_t n=recvfrom(vn_fd,p,sizeof(p),0,(struct sockaddr*)&peer,&pl);
        if(n<0){if(errno==EINTR)continue;if(errno!=EAGAIN&&errno!=EWOULDBLOCK){perror("NAV_RECV");close(vn_fd);vn_fd=-1;}break;}
        VNData d;if(peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr(VN_PEER)||!vn_decode(&d,p,(size_t)n))continue;
        if(vn_accept(&d,vn_now())){printf("NAV_UI seq=%lu state=%u maneuver=%u turn=%lu trip=%lu eta=%lu\n",(unsigned long)d.seq,(unsigned)d.state,(unsigned)d.maneuver,(unsigned long)d.turn,(unsigned long)d.trip,(unsigned long)d.eta);fflush(stdout);}
    }
    if(vn_seen&&!vn_fresh()){vn_seen=0;puts("NAV_UI_STALE");fflush(stdout);}
}
static void vn_close(void){if(vn_fd>=0)close(vn_fd);vn_fd=-1;vn_seen=0;}
static const char *vn_label(unsigned m){static const char *const labels[]={"NO MANEUVER","TURN LEFT","TURN RIGHT","CONTINUE STRAIGHT","MAKE U-TURN","SLIGHT LEFT","SLIGHT RIGHT","ROUNDABOUT","DESTINATION"};return m<=8?labels[m]:labels[0];}
static const char *vn_status(void){if(!vn_fresh())return "NO LIVE ROUTE";switch(vn_data.state){case 0:return "NAVIGATION STOPPED";case 1:return vn_label(vn_data.maneuver);case 2:return "REROUTING";case 3:return "DESTINATION REACHED";default:return "NO LIVE ROUTE";}}
static void vn_distance(char *b,size_t n,uint32_t m){if(m>=1000)snprintf(b,n,"%.1f km",m/1000.0);else snprintf(b,n,"%lu m",(unsigned long)m);}
#endif
