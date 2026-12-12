/* Bounded CHV protocol proxy. Bind only the current bcm0 IPv4 address.
 * No SSH credentials, shell, or wildcard listening. Backend authenticates token. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <time.h>
#include "voice_wifi.h"
static volatile sig_atomic_t running=1;
static void stop(int n){(void)n;running=0;}
static struct sockaddr_in address(struct in_addr ip){struct sockaddr_in a={0};
#ifdef __QNXNTO__
a.sin_len=sizeof a;
#endif
a.sin_family=AF_INET;a.sin_port=htons(8095);a.sin_addr=ip;return a;}
static int waitfd(int fd,int writing,int seconds){fd_set f;FD_ZERO(&f);FD_SET(fd,&f);struct timeval tv={seconds,0};return running&&select(fd+1,writing?NULL:&f,writing?&f:NULL,NULL,&tv)>0;}
static int transfer(int fd,void *buf,size_t n,int writing,int seconds){unsigned char *p=buf;while(n&&running){if(!waitfd(fd,writing,seconds))return 0;ssize_t got=writing?send(fd,p,n,0):recv(fd,p,n,0);if(got<=0)return 0;p+=got;n-=got;}return n==0;}
static uint32_t length(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static int relay(int client){unsigned char hdr[40],reply[5],buf[4096];int guest=-1,ok=0;
    if(!transfer(client,hdr,40,0,8)||(memcmp(hdr,"CHV1",4)&&memcmp(hdr,"CHV2",4)))return 0;
    uint32_t n=length(hdr+36);if(n>256000||(n&&(n<3200||n%2)))return 0;
    struct in_addr ip;inet_pton(AF_INET,"192.168.100.3",&ip);struct sockaddr_in a=address(ip);
    guest=socket(AF_INET,SOCK_STREAM,0);if(guest<0)return 0;
    int f=fcntl(guest,F_GETFL,0);if(f<0||fcntl(guest,F_SETFL,f|O_NONBLOCK)<0)goto done;
    if(connect(guest,(struct sockaddr*)&a,sizeof a)<0){if(errno!=EINPROGRESS||!waitfd(guest,1,5))goto done;int err=0;socklen_t len=sizeof err;if(getsockopt(guest,SOL_SOCKET,SO_ERROR,&err,&len)<0||err)goto done;}
    if(!transfer(guest,hdr,40,1,8))goto done;
    while(n){size_t take=n<sizeof buf?n:sizeof buf;if(!transfer(client,buf,take,0,8)||!transfer(guest,buf,take,1,8))goto done;n-=take;}
    if(!transfer(guest,reply,5,0,120))goto done;
    n=length(reply+1);if(n>2000000||reply[0]>1||!transfer(client,reply,5,1,8))goto done;
    while(n){size_t take=n<sizeof buf?n:sizeof buf;if(!transfer(guest,buf,take,0,8)||!transfer(client,buf,take,1,8))goto done;n-=take;}
    ok=1;
done:close(guest);return ok;}
int main(void){
#ifdef __QNXNTO__
    /* Kernel releases this advisory lock even on crash/reboot; no stale mkdir lock. */
    int lockfd=open("/var/data/hypervisor/network/voice-proxy-v57.lock",O_CREAT|O_RDWR,0600);
    struct flock lock={0};lock.l_type=F_WRLCK;lock.l_whence=SEEK_SET;
    if(lockfd<0||fcntl(lockfd,F_SETLK,&lock)<0){perror("VOICE_PROXY lock");return 1;}
#endif
    int listener=-1;struct in_addr bound={0};signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGPIPE,SIG_IGN);setvbuf(stdout,NULL,_IONBF,0);
    while(running){struct in_addr ip={0};int have=voice_wifi_ipv4(&ip);if(listener>=0&&(!have||ip.s_addr!=bound.s_addr)){close(listener);listener=-1;}
        if(listener<0&&have){listener=socket(AF_INET,SOCK_STREAM,0);if(listener>=0){int yes=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);struct sockaddr_in a=address(ip);if(bind(listener,(struct sockaddr*)&a,sizeof a)<0||listen(listener,4)<0){perror("VOICE_PROXY bind/listen");close(listener);listener=-1;}else{bound=ip;printf("VOICE_PROXY_READY %s:8095\n",inet_ntoa(ip));}}}
        if(listener<0){sleep(2);continue;}if(!waitfd(listener,0,2))continue;int c=accept(listener,NULL,NULL);if(c>=0){int f=fcntl(c,F_GETFL,0);if(f>=0&&fcntl(c,F_SETFL,f|O_NONBLOCK)==0)printf("VOICE_PROXY request %s\n",relay(c)?"complete":"failed");close(c);}}
    if(listener>=0)close(listener);
    return 0;}
