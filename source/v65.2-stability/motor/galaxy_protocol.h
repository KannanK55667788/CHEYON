#ifndef GALAXY_PROTOCOL_H
#define GALAXY_PROTOCOL_H
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <time.h>
#include <signal.h>
#include <stdatomic.h>
_Static_assert(ATOMIC_INT_LOCK_FREE==2,"lock-free stop flag required");
#define GAL_W 800
#define GAL_H 480
#define GAL_BYTES (GAL_W*GAL_H*3u)
#define GAL_PORT 8090
#define GAL_MAGIC 0x47414c31u
static _Atomic int running=1;
static void stop(int s){(void)s;running=0;}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static inline void nap(double sec){if(sec<=0)return;struct timespec t={(time_t)sec,(long)((sec-(time_t)sec)*1e9)};while(running&&nanosleep(&t,&t)<0&&errno==EINTR){}}
static int nonblock(int fd){int f=fcntl(fd,F_GETFL,0);return f<0?-1:fcntl(fd,F_SETFL,f|O_NONBLOCK);}
static int waitio(int fd,short ev,double deadline){while(running){double left=deadline-now();if(left<=0){errno=ETIMEDOUT;return -1;}struct pollfd p={fd,ev,0};int r=poll(&p,1,(int)(left*1000)+1);if(r>0){if(p.revents&ev)return 0;errno=EIO;return -1;}if(r==0){errno=ETIMEDOUT;return -1;}if(errno!=EINTR)return -1;}errno=EINTR;return -1;}
static int transfer(int fd,void *buf,size_t n,int tx,double deadline){unsigned char *p=buf;while(n&&running){if(waitio(fd,tx?POLLOUT:POLLIN,deadline)<0)return -1;ssize_t k=tx?send(fd,p,n,0):recv(fd,p,n,0);if(k>0){p+=k;n-=(size_t)k;}else if(k==0){errno=ECONNRESET;return -1;}else if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)return -1;}return n?-1:0;}
static void signals(void){signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGPIPE,SIG_IGN);}
#endif
