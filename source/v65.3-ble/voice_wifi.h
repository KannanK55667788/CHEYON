#ifndef VISTEON_VOICE_WIFI_H
#define VISTEON_VOICE_WIFI_H
#include <sys/ioctl.h>
#include <net/if.h>
#ifdef __QNXNTO__
#include <sys/sockio.h>
#endif
static int voice_wifi_ipv4(struct in_addr *ip){
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return 0;
    struct ifreq req;memset(&req,0,sizeof req);snprintf(req.ifr_name,sizeof req.ifr_name,"bcm0");
    int ok=ioctl(fd,SIOCGIFADDR,&req)==0;close(fd);
    if(!ok||req.ifr_addr.sa_family!=AF_INET)return 0;
    *ip=((struct sockaddr_in*)&req.ifr_addr)->sin_addr;return ip->s_addr!=0;
}
#endif
