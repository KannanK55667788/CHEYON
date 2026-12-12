static int connect_host(const char *ip){
    struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_port=htons(GAL_PORT);
    if(inet_pton(AF_INET,ip,&a.sin_addr)!=1){errno=EINVAL;return -1;}
    int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return -1;
    if(nonblock(fd)<0)goto fail;
    if(connect(fd,(struct sockaddr *)&a,sizeof(a))<0){if(errno!=EINPROGRESS&&errno!=EWOULDBLOCK)goto fail;if(waitio(fd,POLLOUT,now()+2)<0)goto fail;int err=0;socklen_t len=sizeof(err);if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&len)<0)goto fail;if(err){errno=err;goto fail;}}
    return fd;
fail:close(fd);return -1;
}
/* V65.2 independent frame transport. No TCP/ACK waits on renderer. */
#include <pthread.h>
#include <stdatomic.h>
static pthread_mutex_t frame_lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned char frame_pending[GAL_BYTES],frame_tx[GAL_BYTES];
static unsigned frame_version;
static double frame_at;
static _Atomic unsigned tx_seq,tx_count,tx_lost,frame_drops;
static void frame_offer(void){if(pthread_mutex_trylock(&frame_lock)){atomic_fetch_add(&frame_drops,1);return;}memcpy(frame_pending,framebuffer,GAL_BYTES);frame_version++;frame_at=now();pthread_mutex_unlock(&frame_lock);}
static void *frame_worker(void *arg){const char *host=arg;int fd=-1;unsigned seen=0;uint32_t seq=0;
    while(running){if(fd<0){fd=connect_host(host);if(fd<0){nap(.5);continue;}printf("CLUSTER_CONNECTED %s:%d\n",host,GAL_PORT);}
        int fresh=0;pthread_mutex_lock(&frame_lock);if(seen!=frame_version){seen=frame_version;if(now()-frame_at<=.3){memcpy(frame_tx,frame_pending,GAL_BYTES);fresh=1;}}pthread_mutex_unlock(&frame_lock);
        if(!fresh){nap(.005);continue;}
        uint32_t h[4]={htonl(GAL_MAGIC),htonl(++seq),htonl(GAL_BYTES),htonl(0)},ack=0;double deadline=now()+2;
        if(transfer(fd,h,sizeof h,1,deadline)||transfer(fd,frame_tx,GAL_BYTES,1,deadline)||transfer(fd,&ack,sizeof ack,0,deadline)||ntohl(ack)!=seq){atomic_fetch_add(&tx_lost,1);printf("CLUSTER_LINK_LOST\n");close(fd);fd=-1;nap(.5);continue;}
        atomic_store(&tx_seq,seq);atomic_fetch_add(&tx_count,1);
    }if(fd>=0)close(fd);return NULL;
}
static int snapshot(const char *path){FILE *f=fopen(path,"wb");if(!f)return -1;fprintf(f,"P6\n%d %d\n255\n",GAL_W,GAL_H);int ok=fwrite(framebuffer,1,GAL_BYTES,f)==GAL_BYTES;return fclose(f)==0&&ok?0:-1;}
int main(int argc,char **argv){
    const char *host="192.168.101.1";int fps=15,bench=0;const char *out=NULL;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--host")&&i+1<argc)host=argv[++i];
        else if(!strcmp(argv[i],"--live-analog")||!strcmp(argv[i],"--live"))live_mode=1;
        else if(!strcmp(argv[i],"--fps")&&i+1<argc)fps=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--bench")&&i+1<argc)bench=atoi(argv[++i]);
        else if(!strcmp(argv[i],"--snapshot")&&i+1<argc)out=argv[++i];
        else{fprintf(stderr,"Usage: %s [--live-analog] [--host IP] [--fps 1..30] [--bench FRAMES] [--snapshot FILE]\n",argv[0]);return 2;}}
    struct in_addr test;if(fps<1||fps>30||bench<0||inet_pton(AF_INET,host,&test)!=1||(out&&!bench)){fprintf(stderr,"Invalid arguments; snapshot requires bench mode\n");return 2;}
    signals();if(live_mode&&!bench){live_fd=live_open();if(live_fd<0){perror("TELEMETRY_BIND");return 1;}digital_fd=open_telemetry(18102);if(digital_fd<0){perror("DIGITAL_BIND");close(live_fd);return 1;}}if(init_assets()){fprintf(stderr,"Asset decode failed\n");return 1;}
    if(!bench&&gal_log_start()){fputs("Logger creation failed\n",stderr);return 1;}
    printf("GALAXY_GUEST_READY V65_2_ASYNC_FRAME %dx%d RGB24 target=%d %s\n",GAL_W,GAL_H,fps,live_mode?"LIVE_SENSORS":"SIMULATION");fflush(stdout);
    pthread_t sender;if(!bench&&pthread_create(&sender,NULL,frame_worker,(void*)host)){fputs("Frame worker creation failed\n",stderr);return 1;}
    VehicleData v={0};unsigned frames=0,last_tx=0;double begin=now(),prev=begin,report=begin,render_sum=0,render_max=0;
    while(running){
        double t=now(),dt=bench?1.0/fps:clamp(t-prev,0,.25);prev=t;if(live_mode){live_poll();digital_poll();horn_poll();if(!bench){vn_poll();cp_poll();cockpit_clock_poll();}memset(&v,0,sizeof(v));v.gear=(digital_mask()&DG_GEAR)?"PRND"[digital_data.gear]:'-';v.rpm=display_rpm_valid()?display_rpm:0;v.speed=dg_speed((unsigned)v.rpm);v.street="";v.distance=200;if(vn_fresh()&&vn_data.state==1&&v.gear=='D'){v.distance=vn_data.turn;v.maneuver=(vn_data.maneuver==1||vn_data.maneuver==5)?-1:(vn_data.maneuver==2||vn_data.maneuver==6)?1:0;}v.fuel=(live_mask()&VT_FUEL)?100.0*live_data.fuel/255:0;v.battery=(live_mask()&VT_ADC0)?100.0*live_data.adc0/255:0;}else update_vehicle(&v,dt);road_update(&v,dt);draw(&v,GAL_W,GAL_H,0);double render=now()-t;
        render_sum+=render;if(render>render_max)render_max=render;
        if(!bench)frame_offer();
        frames++;double end=now();
        if(bench){if(frames>=(unsigned)bench)break;continue;}
        if(end-report>=5){unsigned sent=atomic_load(&tx_count);printf("CLUSTER_TX_FPS=%.2f RENDER_FPS=%.2f RENDER_MS_AVG=%.2f MAX=%.2f SPEED=%.1f RPM=%.0f GEAR=%c SEQ=%u LINK_LOST=%u FRAME_BUSY=%u LOG_DROPS=%u\n",(sent-last_tx)/(end-report),frames/(end-report),1000*render_sum/frames,1000*render_max,v.speed,v.rpm,v.gear,atomic_load(&tx_seq),atomic_load(&tx_lost),atomic_load(&frame_drops),atomic_load(&gal_log_dropped));last_tx=sent;if(live_mode)printf("LIVE_ADC SEQ=%u VALID=0x%02X FUEL=%u ACCEL=%u HORN=%u\n",live_data.seq,live_mask(),live_data.fuel,live_data.accel,(unsigned)horn_active());fflush(stdout);report=end;frames=0;render_sum=render_max=0;}
        nap(1.0/fps-(end-t));
    }
    int rc=0;if(bench){printf("BENCH_FRAMES=%u AVG_RENDER_MS=%.2f MAX_RENDER_MS=%.2f\n",frames,frames?1000*render_sum/frames:0,1000*render_max);if(out&&snapshot(out)){perror("snapshot");rc=1;}}
    if(!bench)pthread_join(sender,NULL);
    if(live_fd>=0)close(live_fd);
    if(digital_fd>=0)close(digital_fd);
    if(horn_fd>=0)close(horn_fd);
    vn_close();cp_close();cockpit_clock_close();
    free(font_pixels);free(car_pixels);free(galaxy_pixels);if(!bench)_Exit(rc);return rc;
}
