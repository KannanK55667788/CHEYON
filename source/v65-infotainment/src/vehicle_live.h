#ifndef CHEYON_VEHICLE_LIVE_H
#define CHEYON_VEHICLE_LIVE_H
#include <stdio.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include "vehicle_wire.h"
#include "digital_wire.h"
#include "telemetry_display.h"
#ifndef CHEYON_LOCAL
#define CHEYON_LOCAL "192.168.100.3"
#define CHEYON_PEER "192.168.100.1"
#endif
static int cv_a=-1,cv_d=-1;
static double cv_at=-100,cv_dt=-100,cv_retry=-100;
static VTData cv_analog;static DGData cv_digital;
static unsigned cv_amask,cv_dmask;
static DisplayRpm cv_rpm_cache;
#define cv_display_rpm (cv_rpm_cache.value)
static double cv_now(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return ts.tv_sec+ts.tv_nsec*1e-9;}
static int cv_rpm_valid(void){return dr_valid(&cv_rpm_cache,cv_now());}
static int cv_rpm_held(void){return dr_held(&cv_rpm_cache,cv_now(),!!(cv_dmask&DG_RPM));}
static int cv_open(unsigned port){
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return -1;
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=inet_addr(CHEYON_LOCAL);
    int f=fcntl(fd,F_GETFL,0);
    if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof(a))<0){close(fd);return -1;}return fd;
}
static void cv_poll(void){
    double t=cv_now();
    if(t-cv_retry>=1){cv_retry=t;if(cv_a<0)cv_a=cv_open(8110);if(cv_d<0)cv_d=cv_open(8112);}
    for(int i=0;i<2;i++){
        int fd=i?cv_d:cv_a;if(fd<0)continue;
        for(int k=0;k<32;k++){
            union{uint32_t w[VT_WORDS];unsigned char b[VT_WORDS*4+1];}p;
            struct sockaddr_in peer={0};socklen_t pl=sizeof(peer);
            ssize_t n=recvfrom(fd,p.b,sizeof(p.b),0,(struct sockaddr*)&peer,&pl);
            if(n<0){if(errno==EINTR)continue;break;}
            if(peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr(CHEYON_PEER))continue;
            if(i){DGData d;if(n==DG_WORDS*4&&!dg_decode(&d,p.w)){cv_digital=d;cv_dt=t;dr_update(&cv_rpm_cache,t,!!(d.mask&DG_RPM),d.rpm);}}
            else{VTData a;if(n==VT_WORDS*4&&!vt_decode(&a,p.w)){cv_analog=a;cv_at=t;}}
        }
    }
    cv_amask=t-cv_at<=2.5?cv_analog.mask:0;cv_dmask=t-cv_dt<=.75?cv_digital.mask:0;
    static double report=-100;
    if(t-report>=5){report=t;printf("CHEYON_LIVE ANALOG=0x%02X DIGITAL=0x%02X GEAR=%c RPM=%u SPEED=%.2f FUEL_RAW=%u\n",cv_amask,cv_dmask,(cv_dmask&DG_GEAR)?"PRND"[cv_digital.gear]:'-',(cv_dmask&DG_RPM)?cv_digital.rpm:0,(cv_dmask&DG_RPM)?dg_speed(cv_digital.rpm):0,(cv_amask&VT_FUEL)?cv_analog.fuel:0);fflush(stdout);}

}
#endif
