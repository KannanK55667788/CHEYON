#ifndef CHEYON_CAMERA_LIVE_H
#define CHEYON_CAMERA_LIVE_H
/* Debian-only TCP camera receiver. Network I/O is confined to worker thread. */
#include <pthread.h>
#include <stdatomic.h>
#include <poll.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#define CC_W 640
#define CC_H 480
#define CC_BYTES (CC_W*CC_H*2)
#define CC_RGB_BYTES (CC_W*CC_H*3)
#define CC_MAGIC 0x5643414du
#define CC_PORT 8120
#define CC_STALE .75
#ifndef CC_LOCAL
#define CC_LOCAL "192.168.100.3"
#define CC_PEER "192.168.100.1"
#endif
static pthread_mutex_t cc_mu=PTHREAD_MUTEX_INITIALIZER;
static pthread_t cc_thread;
static atomic_int cc_stop;
static int cc_started,cc_valid;
static uint64_t cc_generation;
static double cc_received;
static unsigned char cc_latest[CC_BYTES],cc_input[CC_BYTES];
static double cc_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static void cc_invalidate(void){pthread_mutex_lock(&cc_mu);cc_valid=0;pthread_mutex_unlock(&cc_mu);}
static int cc_nonblock(int fd){int f=fcntl(fd,F_GETFL,0);return f>=0&&fcntl(fd,F_SETFL,f|O_NONBLOCK)==0&&fcntl(fd,F_SETFD,FD_CLOEXEC)==0;}
static int cc_exact(int fd,void *buf,size_t left,double deadline){unsigned char *p=buf;
    while(left&&!atomic_load(&cc_stop)&&cc_now()<deadline){
        struct pollfd pf={.fd=fd,.events=POLLIN};int r=poll(&pf,1,100);
        if(r<0){if(errno==EINTR)continue;return 0;}
        if(!r)continue;
        if(!(pf.revents&POLLIN))return 0;
        ssize_t n=recv(fd,p,left,0);
        if(n<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
        if(n<=0)return 0;
        p+=n;left-=(size_t)n;
    }return left==0;
}
static int cc_listen(void){int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return -1;
    int one=1;setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(CC_PORT);a.sin_addr.s_addr=inet_addr(CC_LOCAL);
    if(!cc_nonblock(fd)||bind(fd,(struct sockaddr*)&a,sizeof a)<0||listen(fd,2)<0){close(fd);return -1;}return fd;
}
static void *cc_worker(void *arg){(void)arg;int l=-1,reported=0;
    while(!atomic_load(&cc_stop)){
        if(l<0){l=cc_listen();if(l<0){if(!reported){fprintf(stderr,"CAMERA_BIND_FAILED port=%d (stop old Python receiver if active)\n",CC_PORT);reported=1;}struct timespec ts={0,200000000};nanosleep(&ts,NULL);continue;}reported=0;printf("CAMERA_RECEIVER_READY port=%d\n",CC_PORT);fflush(stdout);}
        struct pollfd pf={.fd=l,.events=POLLIN};int r=poll(&pf,1,100);if(r<0){if(errno==EINTR)continue;close(l);l=-1;continue;}if(!r)continue;if(!(pf.revents&POLLIN)){close(l);l=-1;continue;}
        struct sockaddr_in peer={0};socklen_t plen=sizeof peer;int fd=accept(l,(struct sockaddr*)&peer,&plen);if(fd<0)continue;
        if(peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr(CC_PEER)||!cc_nonblock(fd)){close(fd);continue;}
        printf("CAMERA_PEER_CONNECTED\n");fflush(stdout);uint32_t prev=0;int have=0;unsigned count=0;double report=cc_now();
        while(!atomic_load(&cc_stop)){
            uint32_t h[5];double deadline=cc_now()+2.0;
            if(!cc_exact(fd,h,sizeof h,deadline))break;
            for(int i=0;i<5;i++)h[i]=ntohl(h[i]);
            if(h[0]!=CC_MAGIC||h[2]!=CC_W||h[3]!=CC_H||h[4]!=CC_BYTES)break;
            if(!cc_exact(fd,cc_input,CC_BYTES,deadline))break;
            if(have&&(int32_t)(h[1]-prev)<=0)break;
            have=1;prev=h[1];
            pthread_mutex_lock(&cc_mu);memcpy(cc_latest,cc_input,CC_BYTES);cc_received=cc_now();cc_generation++;cc_valid=1;pthread_mutex_unlock(&cc_mu);
            count++;double now=cc_now();if(now-report>=5){printf("CAMERA_RX_FPS=%.2f SEQ=%u\n",count/(now-report),prev);fflush(stdout);count=0;report=now;}
        }
        close(fd);cc_invalidate();printf("CAMERA_PEER_DISCONNECTED\n");fflush(stdout);
    }
    if(l>=0)close(l);
    cc_invalidate();return NULL;
}
static int cc_start(void){if(cc_started)return 1;atomic_store(&cc_stop,0);if(pthread_create(&cc_thread,NULL,cc_worker,NULL))return 0;cc_started=1;return 1;}
static void cc_shutdown(void){if(cc_started){atomic_store(&cc_stop,1);pthread_join(cc_thread,NULL);cc_started=0;}}
/* Render thread: never waits on the receiver lock. Timestamp is local monotonic receipt time. */
static int cc_copy(unsigned char *dst,uint64_t *generation,double *stamp){
    if(pthread_mutex_trylock(&cc_mu)!=0)return 0;
    int changed=0;
    if(!cc_valid)*stamp=-100;
    else if(cc_generation!=*generation){memcpy(dst,cc_latest,CC_BYTES);*generation=cc_generation;*stamp=cc_received;changed=1;}
    pthread_mutex_unlock(&cc_mu);return changed;
}
static unsigned char cc_clip(int x){return x<0?0:x>255?255:(unsigned char)x;}
static void cc_rgb(unsigned char *out,const unsigned char *in){
    for(size_t i=0,j=0;i<CC_BYTES;i+=4,j+=6){int d=in[i+1]-128,e=in[i+3]-128;for(int k=0;k<2;k++){int c=in[i+2*k]-16;if(c<0)c=0;out[j+3*k]=cc_clip((298*c+409*e+128)>>8);out[j+3*k+1]=cc_clip((298*c-100*d-208*e+128)>>8);out[j+3*k+2]=cc_clip((298*c+516*d+128)>>8);}}
}
#endif
