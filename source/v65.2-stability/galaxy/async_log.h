#ifndef GALAXY_ASYNC_LOG_H
#define GALAXY_ASYNC_LOG_H
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
/* Never wait for disk or a full log queue on the renderer or frame sender. */
#define LOG_SLOTS 32
#define LOG_BYTES 512
static pthread_mutex_t gal_log_lock=PTHREAD_MUTEX_INITIALIZER;
static char gal_log_queue[LOG_SLOTS][LOG_BYTES];
static unsigned gal_log_head,gal_log_tail;
static _Atomic unsigned gal_log_dropped;
static int gal_log_enabled;
static void *gal_log_worker(void *unused){(void)unused;
    for(;;){char buf[LOG_BYTES];int got=0;pthread_mutex_lock(&gal_log_lock);
        if(gal_log_tail!=gal_log_head){memcpy(buf,gal_log_queue[gal_log_tail],LOG_BYTES);gal_log_tail=(gal_log_tail+1)%LOG_SLOTS;got=1;}
        pthread_mutex_unlock(&gal_log_lock);
        if(got){fputs(buf,stdout);fflush(stdout);}else nap(.02);
        if(!running)break;
    }return NULL;
}
static int gal_log_start(void){pthread_t th;if(pthread_create(&th,NULL,gal_log_worker,NULL))return -1;gal_log_enabled=1;pthread_detach(th);return 0;}
static int gal_log_printf(const char *fmt,...){char b[LOG_BYTES]={0};va_list ap;va_start(ap,fmt);int n=vsnprintf(b,sizeof b,fmt,ap);va_end(ap);if(n<0)return n;
    if(!gal_log_enabled){fputs(b,stdout);fflush(stdout);return n;}
    if(pthread_mutex_trylock(&gal_log_lock)){atomic_fetch_add(&gal_log_dropped,1);return n;}
    unsigned next=(gal_log_head+1)%LOG_SLOTS;if(next==gal_log_tail)atomic_fetch_add(&gal_log_dropped,1);else{memcpy(gal_log_queue[gal_log_head],b,sizeof b);gal_log_head=next;}pthread_mutex_unlock(&gal_log_lock);return n;
}
static int gal_log_puts(const char *s){return gal_log_printf("%s\n",s);}
static void gal_log_perror(const char *s){int e=errno;gal_log_printf("%s errno=%d\n",s,e);}
static int gal_log_flush(FILE *f){return gal_log_enabled?0:fflush(f);}
#define printf gal_log_printf
#define puts gal_log_puts
#define perror gal_log_perror
#define fflush gal_log_flush
#endif
