#ifndef COMPANION_LIVE_H
#define COMPANION_LIVE_H
#include "companion_wire.h"
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
static int cp_fd=-1,cp_link,cp_temp_valid,cp_media_valid,cp_playing,cp_pos_valid,cp_pos_paused,cp_pos_wheel,cp_heading_valid;
static unsigned cp_heading;
static double cp_at[9],cp_retry=-100,cp_lat,cp_lon;
static int cp_temp10,cp_arrival;
static uint32_t cp_approval_nonce;
static uint64_t cp_route_mask;
static unsigned cp_route_counts[CP_ROUTE_MAX/2];
static unsigned cp_rx[9];
static double cp_log_at;
static unsigned cp_position,cp_duration;
typedef struct {double lat,lon;} CPPoint;
static CPPoint cp_route[CP_ROUTE_MAX],cp_route_pending[CP_ROUTE_MAX];
static unsigned cp_route_n,cp_route_n_pending,cp_route_parts,cp_route_seq;
static double cp_route_start;
typedef struct {char text[121],pending[121];unsigned seq,next,total,mask;double start;} CPText;
static CPText cp_text[3];
static double cp_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static int cp_fresh(unsigned k,double limit){return cp_at[k]>0&&cp_now()-cp_at[k]<limit;}
static int cp_connected(void){return cp_fresh(CP_LINK,6)&&cp_link==2;}
static int cp_available(unsigned k,double limit){return cp_connected()&&cp_fresh(k,limit);}
static const char *cp_string(unsigned k){return cp_available(k,25)?cp_text[k-CP_ROAD].text:"";}
static void cp_ingest(const uint8_t *p,size_t n,double now){
    if(!cp_valid(p,n,1))return;
    unsigned k=p[1];
    if(k==CP_LINK){if(p[5]!=2){for(int i=2;i<9;i++)cp_at[i]=0;cp_route_n=cp_route_parts=0;cp_route_mask=0;memset(cp_text,0,sizeof(cp_text));}if(cp_link!=p[5])printf("COMPANION_LINK state=%u\n",p[5]);cp_link=p[5];cp_approval_nonce=cp_u32(p+6);cp_at[k]=now;cp_rx[k]++;return;}
    if(!cp_connected())return;
    if(k==CP_ROUTE){
        if(!cp_route_parts || cp_route_seq!=p[2] || cp_route_parts!=p[4] || now-cp_route_start>180){
            if(p[3]!=0)return; /* only first chunk starts a new generation */
            if(cp_route_seq!=p[2])cp_route_n=0;
            cp_route_seq=p[2];cp_route_parts=p[4];cp_route_mask=0;cp_route_start=now;
        }
        unsigned part=p[3];
        for(unsigned i=0;i<p[5];i++)cp_route_pending[2*part+i]=(CPPoint){cp_i24(p+6+6*i)/40000.0,cp_i24(p+9+6*i)/40000.0};
        cp_route_counts[part]=p[5];cp_route_mask|=UINT64_C(1)<<part;
        uint64_t required=cp_route_parts==64?UINT64_MAX:((UINT64_C(1)<<cp_route_parts)-1);
        if(cp_route_mask!=required)return;
        cp_route_n_pending=2*(cp_route_parts-1)+cp_route_counts[cp_route_parts-1];
        int changed=cp_route_n!=cp_route_n_pending||memcmp(cp_route,cp_route_pending,cp_route_n_pending*sizeof(CPPoint));
        memcpy(cp_route,cp_route_pending,cp_route_n_pending*sizeof(CPPoint));cp_route_n=cp_route_n_pending;
        if(changed){printf("COMPANION_ROUTE points=%u\n",cp_route_n);fflush(stdout);}
    }else if(k>=CP_ROAD&&k<=CP_ARTIST){CPText *s=&cp_text[k-CP_ROAD];
        if(!s->total||s->seq!=p[2]||s->total!=p[4]||now-s->start>12){s->seq=p[2];s->total=p[4];s->start=now;s->mask=0;memset(s->pending,0,sizeof(s->pending));}
        memcpy(s->pending+15*p[3],p+5,15);s->mask|=1u<<p[3];
        if(s->mask!=((1u<<s->total)-1))return;
        if(k==CP_ROAD&&strcmp(s->text,s->pending)){printf("ROAD_RX %s\n",s->pending);fflush(stdout);}
        memcpy(s->text,s->pending,sizeof(s->text));
    }else if(k==CP_TEMP){cp_temp_valid=p[5];cp_temp10=(int16_t)cp_u16(p+6);}
    else if(k==CP_MEDIA){cp_media_valid=p[5];cp_playing=p[6];cp_position=cp_u32(p+7);cp_duration=cp_u32(p+11);}
    else if(k==CP_POS){cp_pos_valid=p[5];cp_lat=(int32_t)cp_u32(p+6)/1e6;cp_lon=(int32_t)cp_u32(p+10)/1e6;cp_arrival=cp_u16(p+14);cp_pos_paused=(p[16]&1)!=0;cp_pos_wheel=(p[16]&2)!=0;cp_heading=cp_u16(p+17);cp_heading_valid=p[19]==1&&cp_heading<360;}
    cp_at[k]=now;cp_rx[k]++;
}
static void cp_poll(void){double now=cp_now();
    if(cp_fd<0&&now-cp_retry>=2){cp_retry=now;int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd>=0){struct sockaddr_in a={0};
#ifdef __QNXNTO__
        a.sin_len=sizeof(a);
#endif
        a.sin_family=AF_INET;a.sin_port=htons(CP_PORT);a.sin_addr.s_addr=inet_addr(VN_LOCAL);int f=fcntl(fd,F_GETFL,0);
        if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof(a))<0)close(fd);else{cp_fd=fd;puts("COMPANION_READY UDP 5110");}}
    }
    if(cp_fd<0)return;
    if(now-cp_log_at>=5){cp_log_at=now;printf("CP_RX link=%u road=%u title=%u artist=%u media=%u pos=%u route=%u points=%u connected=%d roadChars=%zu posValid=%d paused=%d\n",cp_rx[1],cp_rx[3],cp_rx[4],cp_rx[5],cp_rx[6],cp_rx[7],cp_rx[8],cp_route_n,cp_connected(),strlen(cp_string(CP_ROAD)),cp_available(CP_POS,10)&&cp_pos_valid,cp_pos_paused);fflush(stdout);}
    for(int i=0;i<24;i++){uint8_t p[21];struct sockaddr_in a={0};socklen_t al=sizeof(a);ssize_t n=recvfrom(cp_fd,p,sizeof(p),0,(struct sockaddr*)&a,&al);if(n<0){if(errno==EINTR)continue;break;}if(a.sin_family==AF_INET&&a.sin_addr.s_addr==inet_addr(VN_PEER))cp_ingest(p,(size_t)n,cp_now());}
}
static void cp_close(void){if(cp_fd>=0)close(cp_fd);cp_fd=-1;}
static int cp_weather(void){return cp_available(CP_TEMP,12)&&cp_temp_valid;}
static inline int cp_music(void){return cp_available(CP_MEDIA,15)&&cp_media_valid;}
static inline int cp_location(void){return cp_available(CP_POS,10)&&cp_pos_valid;}
#endif
