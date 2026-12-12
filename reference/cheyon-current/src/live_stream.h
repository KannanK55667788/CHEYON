/* Stage 2: one-client, loopback-only MJPEG preview. No GL in the worker.
 * Two fixed RGBA slots; never wait for an encoder/network consumer in render loop. */
#ifndef HORIZON_LIVE_STREAM_H
#define HORIZON_LIVE_STREAM_H
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <fcntl.h>
#include <setjmp.h>
#include <jpeglib.h>

/* Set once during argument parsing, before worker creation. */
static int hs_full_chroma=0;
struct hs_jpeg_error { struct jpeg_error_mgr base; jmp_buf jump; };
static void hs_jpeg_fail(j_common_ptr c){struct hs_jpeg_error *e=(void*)c->err;longjmp(e->jump,1);}
struct hs_jpeg {struct jpeg_compress_struct c; struct hs_jpeg_error err; unsigned char *out; unsigned long size;};
static int hs_encode(const unsigned char *rgba,int w,int h,int quality,unsigned char **out,unsigned long *size){
    struct hs_jpeg *j=calloc(1,sizeof *j);if(!j)return 0;
    j->c.err=jpeg_std_error(&j->err.base);j->err.base.error_exit=hs_jpeg_fail;
    if(setjmp(j->err.jump)){jpeg_destroy_compress(&j->c);free(j->out);free(j);return 0;}
    jpeg_create_compress(&j->c);jpeg_mem_dest(&j->c,&j->out,&j->size);
    j->c.image_width=w;j->c.image_height=h;j->c.input_components=4;j->c.in_color_space=JCS_EXT_RGBA;
    jpeg_set_defaults(&j->c);
    if(hs_full_chroma){for(int i=0;i<j->c.num_components;i++){
        j->c.comp_info[i].h_samp_factor=1;j->c.comp_info[i].v_samp_factor=1;
    }}
    jpeg_set_quality(&j->c,quality,TRUE);jpeg_start_compress(&j->c,TRUE);
    while(j->c.next_scanline<j->c.image_height){
        JSAMPROW row=(JSAMPROW)(rgba+(size_t)(h-1-j->c.next_scanline)*w*4);
        jpeg_write_scanlines(&j->c,&row,1);
    }
    jpeg_finish_compress(&j->c);jpeg_destroy_compress(&j->c);
    *out=j->out;*size=j->size;free(j);return 1;
}
/* Slot states: 0 free, 1 producer owns, 2 pending, 3 worker owns. */
struct hs_stream {
    int fd,w,h,quality,started;pthread_t worker;pthread_mutex_t mu;pthread_cond_t cv;
    atomic_int stop,connected; unsigned char *pixels[2];int state[2];
    unsigned long captured,busy,read_errors,sent,bytes,encode_errors,disconnects,replaced;
    double capture_sum,capture_max,encode_sum,send_sum,first_send,last_send;
};
static int hs_wait(int fd,short ev,int ms){struct pollfd p={.fd=fd,.events=ev};int r=poll(&p,1,ms);return r>0&&(p.revents&ev)!=0;}
static int hs_send(struct hs_stream *s,int fd,const void *buf,size_t len,double deadline){
    const unsigned char *p=buf;
    while(len&&!atomic_load(&s->stop)){
        if(monotime()>=deadline)return 0;
        ssize_t n=send(fd,p,len,MSG_NOSIGNAL|MSG_DONTWAIT);
        if(n>0){p+=n;len-=(size_t)n;continue;}
        if(n<0&&errno==EINTR)continue;
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){hs_wait(fd,POLLOUT,50);continue;}
        return 0;
    }
    return len==0;
}
static int hs_request(struct hs_stream *s,int fd){
    char req[4096];size_t used=0;double deadline=monotime()+2.0;
    while(used<sizeof(req)-1&&!atomic_load(&s->stop)&&monotime()<deadline){
        if(!hs_wait(fd,POLLIN,100))continue;
        ssize_t n=recv(fd,req+used,sizeof(req)-1-used,MSG_DONTWAIT);
        if(n<=0){if(n<0&&(errno==EINTR||errno==EAGAIN))continue;return 0;}
        used+=(size_t)n;req[used]=0;
        if(strstr(req,"\r\n\r\n")){
            if(!strncmp(req,"GET / ",6)||!strncmp(req,"GET /stream.mjpg ",17))return 1;
            const char bad[]="HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            hs_send(s,fd,bad,sizeof bad-1,monotime()+0.5);return 0;
        }
    }
    return 0;
}
static void *hs_worker(void *arg){
    struct hs_stream *s=arg;
    const char hdr[]="HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=horizonframe\r\nCache-Control: no-store, no-cache\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n";
    while(!atomic_load(&s->stop)){
        if(!hs_wait(s->fd,POLLIN,100))continue;
        int fd=accept(s->fd,NULL,NULL);if(fd<0)continue;
        int snd=65536;setsockopt(fd,SOL_SOCKET,SO_SNDBUF,&snd,sizeof snd);
        if(!hs_request(s,fd)||!hs_send(s,fd,hdr,sizeof hdr-1,monotime()+1.0)){close(fd);continue;}
        pthread_mutex_lock(&s->mu);for(int i=0;i<2;i++)if(s->state[i]==2)s->state[i]=0;pthread_mutex_unlock(&s->mu);
        atomic_store(&s->connected,1);fprintf(stderr,"STREAM_CLIENT_CONNECTED\n");
        double report=monotime();unsigned long last=s->sent;
        while(!atomic_load(&s->stop)){
            pthread_mutex_lock(&s->mu);int slot=-1;
            while(!atomic_load(&s->stop)){
                for(int i=0;i<2;i++)if(s->state[i]==2){slot=i;break;}
                if(slot>=0)break;
                pthread_cond_wait(&s->cv,&s->mu);
            }
            if(atomic_load(&s->stop)){pthread_mutex_unlock(&s->mu);break;}
            s->state[slot]=3;pthread_mutex_unlock(&s->mu);
            unsigned char *jpg=NULL;unsigned long size=0;double t=monotime();
            int ok=hs_encode(s->pixels[slot],s->w,s->h,s->quality,&jpg,&size);
            double encoded=monotime();
            pthread_mutex_lock(&s->mu);s->state[slot]=0;pthread_mutex_unlock(&s->mu);
            if(!ok){s->encode_errors++;continue;}
            char part[160];int n=snprintf(part,sizeof part,"--horizonframe\r\nContent-Type: image/jpeg\r\nContent-Length: %lu\r\n\r\n",size);
            double deadline=encoded+1.0;
            ok=n>0&&(size_t)n<sizeof part&&hs_send(s,fd,part,(size_t)n,deadline)&&hs_send(s,fd,jpg,size,deadline)&&hs_send(s,fd,"\r\n",2,deadline);
            free(jpg);if(!ok)break;
            double now=monotime();if(!s->sent)s->first_send=now;s->last_send=now;s->sent++;s->bytes+=size;s->encode_sum+=encoded-t;s->send_sum+=now-encoded;
            if(now-report>=5){fprintf(stderr,"STREAM_TX_FPS=%.2f JPEG_FRAMES=%lu\n",(s->sent-last)/(now-report),s->sent);report=now;last=s->sent;}
        }
        atomic_store(&s->connected,0);close(fd);s->disconnects++;fprintf(stderr,"STREAM_CLIENT_DISCONNECTED\n");
    }
    return NULL;
}
static int hs_start(struct hs_stream *s,int port,int w,int h,int quality){
    memset(s,0,sizeof *s);s->fd=-1;s->w=w;s->h=h;s->quality=quality;
    atomic_init(&s->stop,0);atomic_init(&s->connected,0);
    if(pthread_mutex_init(&s->mu,NULL))return 0;
    if(pthread_cond_init(&s->cv,NULL)){pthread_mutex_destroy(&s->mu);return 0;}
    for(int i=0;i<2;i++)if(!(s->pixels[i]=malloc((size_t)w*h*4)))goto fail;
    s->fd=socket(AF_INET,SOCK_STREAM,0);if(s->fd<0)goto fail;
    int reuse=1;setsockopt(s->fd,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof reuse);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    if(bind(s->fd,(struct sockaddr*)&addr,sizeof addr)||listen(s->fd,2))goto fail;
    if(fcntl(s->fd,F_SETFL,O_NONBLOCK)<0)goto fail;
    if(pthread_create(&s->worker,NULL,hs_worker,s))goto fail;
    s->started=1;fprintf(stderr,"STREAM_LISTEN=127.0.0.1:%d QUALITY=%d\n",port,quality);return 1;
fail:
    if(s->fd>=0)close(s->fd);
    for(int i=0;i<2;i++)free(s->pixels[i]);
    pthread_cond_destroy(&s->cv);pthread_mutex_destroy(&s->mu);return 0;
}
/* Keep at most one pending slot. Overwrite the pending frame if necessary.
 * Render thread calls this after glFinish; readback cost is included in frame time. */
static unsigned char *hs_reserve(struct hs_stream *s,int *slot){
    if(!s->started||!atomic_load(&s->connected))return NULL;
    if(pthread_mutex_trylock(&s->mu)){s->busy++;return NULL;}
    int pick=-1;for(int i=0;i<2;i++)if(s->state[i]==2){pick=i;s->replaced++;break;}
    if(pick<0)for(int i=0;i<2;i++)if(s->state[i]==0){pick=i;break;}
    if(pick>=0)s->state[pick]=1;else s->busy++;
    pthread_mutex_unlock(&s->mu);*slot=pick;return pick>=0?s->pixels[pick]:NULL;
}
static void hs_publish(struct hs_stream *s,int slot,int ok,double duration){
    pthread_mutex_lock(&s->mu);s->state[slot]=ok?2:0;pthread_cond_signal(&s->cv);pthread_mutex_unlock(&s->mu);
    if(ok){s->captured++;s->capture_sum+=duration;if(duration>s->capture_max)s->capture_max=duration;}else s->read_errors++;
}
static void hs_stop(struct hs_stream *s){
    if(!s->started)return;
    pthread_mutex_lock(&s->mu);atomic_store(&s->stop,1);pthread_cond_broadcast(&s->cv);pthread_mutex_unlock(&s->mu);
    pthread_join(s->worker,NULL);close(s->fd);
    double span=s->last_send-s->first_send;
    printf("STREAM_CAPTURED=%lu\nSTREAM_REPLACED=%lu\nSTREAM_BUSY_DROPS=%lu\nSTREAM_READ_ERRORS=%lu\nSTREAM_SENT=%lu\nSTREAM_JPEG_BYTES=%lu\nSTREAM_ENCODE_ERRORS=%lu\nSTREAM_CLIENT_DISCONNECTS=%lu\nSTREAM_CAPTURE_AVG_MS=%.3f\nSTREAM_CAPTURE_MAX_MS=%.3f\nSTREAM_ENCODE_AVG_MS=%.3f\nSTREAM_SEND_AVG_MS=%.3f\nSTREAM_TX_AVG_FPS=%.2f\n",s->captured,s->replaced,s->busy,s->read_errors,s->sent,s->bytes,s->encode_errors,s->disconnects,s->captured?s->capture_sum*1000/s->captured:0,s->capture_max*1000,s->sent?s->encode_sum*1000/s->sent:0,s->sent?s->send_sum*1000/s->sent:0,s->sent>1&&span>0?(s->sent-1)/span:0);
    for(int i=0;i<2;i++)free(s->pixels[i]);
    pthread_cond_destroy(&s->cv);pthread_mutex_destroy(&s->mu);s->started=0;
}
#endif
