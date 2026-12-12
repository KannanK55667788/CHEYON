#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <errno.h>
#include "horn_wire.h"
#define HOLD_TIME_MS 500u
#define POLL_DELAY_NS 10000000L
#define HEARTBEAT_MS 100u
static volatile sig_atomic_t running=1;
static void stop_handler(int sig){(void)sig;running=0;}
static uint64_t get_time_ms(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return (uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;}
static int set_buzzer(int state){return system(state?"/bin/gpio-rp1 set 25 dh":"/bin/gpio-rp1 set 25 dl");}
static int gpio_init(void){if(system("/bin/gpio-rp1 set 25 op pn dl")!=0)return -1;return system("/bin/gpio-rp1 set 24 ip pu")==0?0:-1;}
static int read_ir(void){FILE *fp=popen("/bin/gpio-rp1 get 24","r");if(!fp)return -1;char b[256];int level=-1;while(fgets(b,sizeof b,fp)){char *p=strstr(b,"level=");if(p&&(p[6]=='0'||p[6]=='1'))level=p[6]-'0';}return pclose(fp)==0?level:-1;}
static int publish(int fd,const struct sockaddr_in *a,int state){uint32_t w[2];horn_encode(w,state);return sendto(fd,w,sizeof w,0,(const struct sockaddr *)a,sizeof *a)==sizeof w?0:-1;}
int main(void){
    int rc=EXIT_SUCCESS,state=0;unsigned long count=0,net_errors=0;uint64_t detection=0,last_tx=0;int sent=-1;
    setvbuf(stdout,NULL,_IONBF,0);signal(SIGINT,stop_handler);signal(SIGTERM,stop_handler);
    /* Bound network work. Fail before driving GPIO if socket setup fails. */
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0){perror("socket");return 1;}
    int flags=fcntl(fd,F_GETFL,0);struct sockaddr_in a={0},local={0};a.sin_family=local.sin_family=AF_INET;a.sin_port=htons(HORN_PORT);a.sin_addr.s_addr=inet_addr("192.168.101.2");local.sin_addr.s_addr=inet_addr("192.168.101.1");
    if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&local,sizeof local)<0){perror("horn socket setup");close(fd);return 1;}
    if(gpio_init()){fprintf(stderr,"GPIO initialization failed\n");set_buzzer(0);close(fd);return 1;}
    printf("IR_HORN_READY GPIO24 active-low GPIO25 active-high hold=500ms UDP %u\n",HORN_PORT);
    while(running){
        int ir=read_ir();if(ir<0){fprintf(stderr,"IR GPIO read failed\n");rc=EXIT_FAILURE;break;}
        uint64_t t=get_time_ms();int desired=state;
        if(!ir){detection=t;desired=1;}else if(state&&t-detection>=HOLD_TIME_MS)desired=0;
        if(desired!=state){if(set_buzzer(desired)){fprintf(stderr,"Buzzer GPIO write failed\n");rc=EXIT_FAILURE;break;}state=desired;if(state)count++;printf("HORN %s count=%lu\n",state?"ACTIVE":"CLEARED",count);}
        if(sent!=state||t-last_tx>=HEARTBEAT_MS){if(publish(fd,&a,state)){if(++net_errors==1||net_errors%100==0)perror("Horn UDP send");}sent=state;last_tx=t;}
        struct timespec pause={0,POLL_DELAY_NS};nanosleep(&pause,NULL);
    }
    if(set_buzzer(0)){fprintf(stderr,"Final buzzer OFF failed\n");rc=EXIT_FAILURE;}
    /* Repeated clear plus receiver expiry covers packet loss. */
    for(int i=0;i<3;i++)publish(fd,&a,0);
    close(fd);printf("HORN_STOPPED alerts=%lu network_errors=%lu\n",count,net_errors);return rc;
}
