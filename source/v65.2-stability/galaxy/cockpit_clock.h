#ifndef COCKPIT_CLOCK_H
#define COCKPIT_CLOCK_H
/* Display-only local time mirror. No system clock changes. Trusted bench LAN. */
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <string.h>
#define COCKPIT_CLOCK_PORT 5112
#define CLOCK_MAGIC 0x56434c31u /* VCL1 */
static inline int cockpit_clock_decode(const uint32_t *p,size_t n,unsigned *sec){if(n!=8||ntohl(p[0])!=CLOCK_MAGIC||ntohl(p[1])>=86400)return 0;*sec=ntohl(p[1]);return 1;}
static inline int cockpit_clock_format(unsigned sec,char *out,size_t n){if(sec>=86400||n<6)return 0;snprintf(out,n,"%02u:%02u",sec/3600,(sec/60)%60);return 1;}
#ifdef COCKPIT_CLOCK_SENDER
static void cockpit_clock_send(void){
    static double sent=-100;static int fd=-1;double t=cp_now();if(t-sent<1)return;sent=t;
    if(fd<0){fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return;struct sockaddr_in src={0};src.sin_family=AF_INET;src.sin_addr.s_addr=inet_addr("192.168.100.3");if(bind(fd,(struct sockaddr*)&src,sizeof src)<0){close(fd);fd=-1;return;}int f=fcntl(fd,F_GETFL,0);if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0){close(fd);fd=-1;return;}}
    time_t wall=time(NULL);struct tm tmv;if(!localtime_r(&wall,&tmv)||tmv.tm_year<120)return;
    uint32_t p[2]={htonl(CLOCK_MAGIC),htonl((unsigned)(tmv.tm_hour*3600+tmv.tm_min*60+tmv.tm_sec))};struct sockaddr_in dst={0};dst.sin_family=AF_INET;dst.sin_port=htons(COCKPIT_CLOCK_PORT);dst.sin_addr.s_addr=inet_addr("192.168.101.2");
    static int first=1;ssize_t n=sendto(fd,p,sizeof p,0,(struct sockaddr*)&dst,sizeof dst);if(n==(ssize_t)sizeof p&&first){first=0;puts("CLOCK_TX UDP 5112 (CHEYON local time)");fflush(stdout);}
}
#else
static int clock_fd=-1;static double clock_retry=-100,clock_received=-100;static unsigned clock_seconds;
static void cockpit_clock_poll(void){double now=cp_now();if(clock_fd<0&&now-clock_retry>=2){clock_retry=now;int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd>=0){struct sockaddr_in src={0};
#ifdef __QNXNTO__
    src.sin_len=sizeof src;
#endif
    src.sin_family=AF_INET;src.sin_port=htons(COCKPIT_CLOCK_PORT);src.sin_addr.s_addr=inet_addr("192.168.101.2");int f=fcntl(fd,F_GETFL,0);if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&src,sizeof src)<0)close(fd);else{clock_fd=fd;puts("CLOCK_RX_READY UDP 5112");fflush(stdout);}}}
    if(clock_fd<0)return;
    for(int i=0;i<8;i++){uint32_t p[3];struct sockaddr_in src={0};socklen_t al=sizeof src;ssize_t n=recvfrom(clock_fd,p,sizeof p,0,(struct sockaddr*)&src,&al);if(n<0){if(errno==EINTR)continue;break;}unsigned sec;if(src.sin_family!=AF_INET||src.sin_addr.s_addr!=inet_addr("192.168.100.3")||!cockpit_clock_decode(p,(size_t)n,&sec))continue;if(now-clock_received>5){printf("CLOCK_SYNC CHEYON %02u:%02u\n",sec/3600,(sec/60)%60);fflush(stdout);}clock_received=now;clock_seconds=sec;}
}
static int cockpit_clock_label(char *out,size_t n){double age=cp_now()-clock_received;if(age<0||age>5)return 0;return cockpit_clock_format((clock_seconds+(unsigned)age)%86400,out,n);}
static void cockpit_clock_close(void){if(clock_fd>=0)close(clock_fd);clock_fd=-1;}
#endif
#endif
