#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include "vehicle_wire.h"
#include "digital_wire.h"
/* Separate process: no renderer, TCP frame ACK or BLE API dependency. */
#ifndef FANOUT_INPUT_IP
#define FANOUT_INPUT_IP "192.168.101.2"
#endif
#ifndef FANOUT_HOST_IP
#define FANOUT_HOST_IP "192.168.101.1"
#endif
#define LOCAL_ANALOG 18100
#define LOCAL_DIGITAL 18102
static volatile sig_atomic_t running=1;
static void stop(int sig){(void)sig;running=0;}
static int open_input(unsigned port){int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return -1;struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof a;
#endif
    a.sin_family=AF_INET;a.sin_addr.s_addr=inet_addr(FANOUT_INPUT_IP);a.sin_port=htons(port);int f=fcntl(fd,F_GETFL,0);if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof a)<0){close(fd);return -1;}return fd;}
static int send_packet(int fd,const char *ip,unsigned port,const void *p,size_t n){struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof a;
#endif
    a.sin_family=AF_INET;a.sin_addr.s_addr=inet_addr(ip);a.sin_port=htons(port);return sendto(fd,p,n,0,(struct sockaddr*)&a,sizeof a)==(ssize_t)n?0:-1;}
int main(void){
    signal(SIGTERM,stop);signal(SIGINT,stop);setvbuf(stdout,NULL,_IONBF,0);
    int a=open_input(VT_PORT),d=open_input(DG_PORT),local=socket(AF_INET,SOCK_DGRAM,0);
    int flags=local<0?-1:fcntl(local,F_GETFL,0);
    if(a<0||d<0||flags<0||fcntl(local,F_SETFL,flags|O_NONBLOCK)<0){perror("fanout bind/setup (old GALAXY may own ports)");if(a>=0)close(a);if(d>=0)close(d);if(local>=0)close(local);return 1;}
    struct sockaddr_in l={0};
#ifdef __QNXNTO__
    l.sin_len=sizeof l;
#endif
    l.sin_family=AF_INET;l.sin_addr.s_addr=inet_addr("127.0.0.1");if(bind(local,(struct sockaddr*)&l,sizeof l)<0){perror("loopback bind");close(a);close(d);close(local);return 1;}
    struct pollfd pf[2]={{a,POLLIN,0},{d,POLLIN,0}};unsigned long packets[2]={0},fail=0,local_fail=0,mirror_fail=0,ble_fail=0;int local_errno=0,mirror_errno=0,ble_errno=0;
    puts("VEHICLE_FANOUT_READY input 8100/8102 local 18100/18102 host 8110/8112/8114");
    while(running){int r=poll(pf,2,200);if(r<0){if(errno==EINTR)continue;perror("poll");break;}if(!r)continue;
        for(int i=0;i<2;i++){if(!(pf[i].revents&POLLIN))continue;for(int k=0;k<64;k++){
            union {uint32_t w[VT_WORDS];unsigned char b[VT_WORDS*4+1];} p;struct sockaddr_in peer={0};socklen_t len=sizeof peer;
            ssize_t n=recvfrom(pf[i].fd,p.b,sizeof p.b,0,(struct sockaddr*)&peer,&len);if(n<0){if(errno==EINTR)continue;break;}
            if(peer.sin_family!=AF_INET||peer.sin_addr.s_addr!=inet_addr(FANOUT_HOST_IP))continue;
            if(i){DGData v;if(n!=DG_WORDS*4||dg_decode(&v,p.w))continue;}else{VTData v;if(n!=VT_WORDS*4||vt_decode(&v,p.w))continue;}
            /* Preserve original source port on host mirror; do not synthesize data. */
            int f3=send_packet(local,"127.0.0.1",i?LOCAL_DIGITAL:LOCAL_ANALOG,p.b,(size_t)n);if(f3){local_fail++;local_errno=errno;}
            int f1=send_packet(pf[i].fd,FANOUT_HOST_IP,i?8112:8110,p.b,(size_t)n);if(f1){mirror_fail++;mirror_errno=errno;}
            int f2=send_packet(pf[i].fd,FANOUT_HOST_IP,8114,p.b,(size_t)n);if(f2){ble_fail++;ble_errno=errno;}
            fail+=(f1!=0)+(f2!=0)+(f3!=0);packets[i]++;
            if((packets[0]+packets[1])%500==0)printf("FANOUT analog=%lu digital=%lu send_errors=%lu local=%lu errno=%d mirror=%lu errno=%d ble=%lu errno=%d\n",packets[0],packets[1],fail,local_fail,local_errno,mirror_fail,mirror_errno,ble_fail,ble_errno);
        }}
    }
    close(a);close(d);close(local);return running?1:0;
}
