/* Linux-only tests. Never accesses hardware. */
#define main controller_main
#include "../motor/visteon_vehicle_complete.c"
#undef main
#include <assert.h>
void *mmap_device_memory(void *a,size_t b,int c,int d,unsigned long long e){(void)a;(void)b;(void)c;(void)d;(void)e;return MAP_FAILED;}
int munmap_device_memory(void *p,size_t n){(void)p;(void)n;return 0;}
int pcf8591_init(const char *p){(void)p;return -1;}
int pcf8591_read_channel(int f,uint8_t c,uint8_t *v){(void)f;(void)c;(void)v;return -1;}
void pcf8591_close(int fd){(void)fd;}
static int rx(unsigned port){int fd=socket(AF_INET,SOCK_DGRAM,0);assert(fd>=0);struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);assert(bind(fd,(struct sockaddr*)&a,sizeof a)==0);return fd;}
int main(void){Report r={0};unsigned seen=0;assert(pthread_mutex_lock(&txbox.lock)==0);assert(!publish(&txbox,&r));pthread_mutex_unlock(&txbox.lock);assert(publish(&txbox,&r));Report got;assert(latest(&txbox,&got,&seen));assert(!latest(&txbox,&got,&seen));
    int d=rx(DG_PORT),a=rx(VT_PORT),s=socket(AF_INET,SOCK_DGRAM,0);assert(s>=0);TxArgs arg={.fd=s};arg.dst.sin_family=AF_INET;arg.dst.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    pthread_t th;assert(!pthread_create(&th,NULL,tx_worker,&arg));r.t=now();r.d.gear=3;r.d.mask=DG_GEAR|DG_RPM;r.d.rpm=100;assert(publish(&txbox,&r));struct pollfd p={d,POLLIN,0};assert(poll(&p,1,500)>0);uint32_t w[DG_WORDS];assert(recv(d,w,sizeof w,0)==sizeof w);DGData data;assert(!dg_decode(&data,w)&&data.rpm==100&&data.gear==3);
    nap(.25);assert(nonblock(d)==0);while(recv(d,w,sizeof w,0)>0){}p.revents=0;assert(poll(&p,1,250)==0);atomic_store(&report_stop,1);pthread_join(th,NULL);close(a);close(d);close(s);puts("PASS: trylock producer never waits, valid data forwarded, no stale replay after controller stall");return 0;}
