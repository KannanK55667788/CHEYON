/* Pi5 QNX bench vehicle controller. Derived from the verified direct PWM test.
 * Single I2C owner, no local throttle UDP data. Existing cluster wire protocols.
 * External physical power cutoff and enable pulldown required for powered tests.
 */
#define _QNX_SOURCE 1
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/mman.h>
#include "galaxy_protocol.h"
#include "vehicle_wire.h"
#include "digital_logic.h"
#include "motor_logic.h"
#include "throttle_wire.h" /* timestamp helper and exclusive port only */
#include "pcf8591_adc.h"
#include "battery_soc.h"
#define RIO_BASE 0x1f000e0000ULL
#define RIO_LEN 0x4000
#define IN1 (1u<<5)
#define IN2 (1u<<6)
#define EN (1u<<18)
#define MOTOR_BITS (IN1|IN2|EN)
#define PERIOD .020
static volatile uint32_t *rio;
static _Atomic uint64_t adc_sample[3];
static _Atomic int reader_stop;
static void set_bits(uint32_t b){rio[0x2000/4]=b;}
static void clear_bits(uint32_t b){rio[0x3000/4]=b;}
static void motor_off(void){clear_bits(EN);clear_bits(IN1|IN2);}
static void read_channel(int fd,unsigned ch){
    uint8_t v=0; double start=now();
    int ok=pcf8591_read_channel(fd,ch,&v)==0;
    double end=now(); if(end-start>.15)ok=0;
    atomic_store(&adc_sample[ch],((uint64_t)th_ms(end)<<16)|(ok?0x100u:0u)|v);
}
static void *adc_worker(void *arg){
    int fd=*(int*)arg; double slow=0,battery_next=0;
    while(!atomic_load(&reader_stop)){
        read_channel(fd,2);
        if(now()>=slow){read_channel(fd,1);read_channel(fd,0);slow=now()+.2;}
        if(soc_enabled&&now()>=battery_next){battery_read(fd);battery_next=now()+.17;}
        struct timespec pause={0,20000000};nanosleep(&pause,NULL);
    }
    return NULL;
}
static int sample(unsigned ch,unsigned *raw,unsigned max_age){
    uint64_t v=atomic_load(&adc_sample[ch]);
    *raw=(unsigned)(v&255u);
    return (v&0x100u)&& (uint32_t)(th_ms(now())-(uint32_t)(v>>16))<=max_age;
}
static int endpoint(const char *s,int *out){char *e;long x=strtol(s,&e,10);if(!*s||*e||x<0||x>255)return 0;*out=(int)x;return 1;}
static int send_words(int fd,struct sockaddr_in *to,unsigned port,uint32_t *w,size_t n){to->sin_port=htons(port);return sendto(fd,w,n,0,(struct sockaddr*)to,sizeof(*to))==(ssize_t)n;}
int main(int argc,char **argv){
    int dry=argc==5&&!strcmp(argv[1],"--dry-run"),lo,hi;
    int active_high=argc==5&&!strcmp(argv[4],"--active-high");
    if(argc!=5||(!dry&&strcmp(argv[1],"--drive"))||!endpoint(argv[2],&lo)||!endpoint(argv[3],&hi)||abs(hi-lo)<40||(!active_high&&strcmp(argv[4],"--active-low"))){fprintf(stderr,"Usage: %s --dry-run|--drive RELEASED_RAW FULL_RAW --active-high|--active-low (span >=40)\n",argv[0]);return 2;}
    signals();signal(SIGHUP,stop);setvbuf(stdout,NULL,_IOLBF,0);
    int guard=socket(AF_INET,SOCK_DGRAM,0),s=socket(AF_INET,SOCK_DGRAM,0),adc=-1,started=0,soc_started=0,status=1;
    pthread_t soc_thread;
    struct sockaddr_in local={0},src={0},dst={0};local.sin_family=src.sin_family=dst.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);local.sin_port=htons(TH_PORT);
    inet_pton(AF_INET,"192.168.101.1",&src.sin_addr);inet_pton(AF_INET,"192.168.101.2",&dst.sin_addr);
    if(guard<0||s<0){perror("socket");return 1;}
    if(bind(guard,(struct sockaddr*)&local,sizeof(local))<0){perror("Motor guard port 8103 (stop other controller)");return 1;}
    if(bind(s,(struct sockaddr*)&src,sizeof(src))<0||nonblock(s)<0){perror("Cluster socket setup");return 1;}
    rio=mmap_device_memory(NULL,RIO_LEN,PROT_READ|PROT_WRITE|PROT_NOCACHE,0,RIO_BASE);
    if(rio==MAP_FAILED){perror("RIO mmap");return 1;}
    motor_off();
    if((rio[1]&MOTOR_BITS)!=MOTOR_BITS){puts("Initialize GPIO5/6/18 as outputs first");goto done;}
    if(soc_prepare(dry))goto done;
    adc=pcf8591_init("/dev/i2c1");if(adc<0)goto done;
    pthread_t thread;int rc=pthread_create(&thread,NULL,adc_worker,&adc);
    if(rc){fprintf(stderr,"ADC thread: %s\n",strerror(rc));goto done;}started=1;
    unsigned raw=0;double deadline=now()+3;
    while(running&&!sample(2,&raw,200)&&now()<deadline)nap(.01);
    if(!running||!sample(2,&raw,200)){puts("AIN2 unavailable; motor disabled");goto done;}
    if(soc_enabled){rc=pthread_create(&soc_thread,NULL,soc_worker,NULL);if(rc){fprintf(stderr,"SOC worker: %s\n",strerror(rc));goto done;}soc_started=1;}
    printf("VEHICLE_READY V4.3 MODE=%s PWM=50Hz RELEASE=%d FULL=%d CAPS=D50/R25 INA219=%s BUTTON_ACTIVE=%s\n",dry?"DRY":"DRIVE",lo,hi,soc_enabled?"ENABLED":"DISABLED",active_high?"HIGH":"LOW");
    double t=now(),last=t,quiet_since=t,frame=t,log=t,analog_next=t,digital_next=t,latched=0;
    uint32_t bits=rio[0x0c/4],aseq=0,dseq=0;DGState dg;dg_init(&dg,t,dg_button_level((bits>>27)&1,active_high),(bits>>17)&1);
    MotorState m={.released_since=-1};int last_hall=(bits>>17)&1,dir=0,enabled=0;unsigned delays=0,tx_fail=0;
    unsigned block[8]={0}; double max_gap=0; unsigned min_raw=255,max_raw=0;
    while(running){
        t=now();double gap=t-last;last=t; if(gap>max_gap)max_gap=gap;
        if(gap>.020){motor_off();enabled=dir=0;latched=0;frame=t;motor_reset(&m);delays++;}
        bits=rio[0x0c/4];int physical_button=(bits>>27)&1,b=dg_button_level(physical_button,active_high),h=(bits>>17)&1;
        if(h!=last_hall||gap>.005){quiet_since=t;last_hall=h;}
        unsigned prior_gear=dg.gear;
        dg_step(&dg,t,b,h);
        /* Require a new quiet interval after a gear transition. */
        if(dg.gear!=prior_gear)quiet_since=t;
        int fresh=sample(2,&raw,200),low=lo<hi?lo:hi,high=lo>hi?lo:hi;
        if((int)raw<low-10||(int)raw>high+10)fresh=0;
        double pedal=fresh?pedal_percent(raw,lo,hi):0;
        int quiet=t-quiet_since>=2&&t>=dg.bad_until;
        double duty=motor_step(&m,t,dg.gear,b&&dg.stable_button,fresh,gap<=.020,quiet,pedal);
        block[m.phase]++; if(fresh){if(raw<min_raw)min_raw=raw;if(raw>max_raw)max_raw=raw;}
        int want=duty>0?(dg.gear==3?1:2):0;
        if(!want){if(dir||enabled)motor_off();dir=enabled=0;latched=0;frame=t;}
        else{
            if(dir!=want){motor_off();enabled=0;dir=want;latched=0;frame=t;if(!dry)set_bits(dir==1?IN1:IN2);}
            if(t-frame>=PERIOD){frame+=floor((t-frame)/PERIOD)*PERIOD;latched=duty;}
            double active=fmin(latched,duty);int on=!dry&&active>0&&t-frame<PERIOD*active/100.0;
            if(on!=enabled){if(on)set_bits(EN);else clear_bits(EN);enabled=on;}
        }
        /* Do not log or transmit while enable is high. Nonblocking network only. */
        if(!enabled){
            if(t>=digital_next){DGData d=dg_snapshot(&dg,t,++dseq);uint32_t w[DG_WORDS];dg_encode(w,&d);if(!send_words(s,&dst,DG_PORT,w,sizeof(w)))tx_fail++;digital_next=t+.1;}
            if(t>=analog_next){VTData v={0};v.seq=++aseq;
                if(sample(0,&v.adc0,1000))v.mask|=VT_ADC0;
                if(sample(1,&v.fuel,1000))v.mask|=VT_FUEL;
                if(sample(2,&v.accel,200))v.mask|=VT_ACCEL;
                uint32_t w[VT_WORDS];vt_encode(w,&v);if(!send_words(s,&dst,VT_PORT,w,sizeof(w)))tx_fail++;analog_next=t+.2;
                if(soc_enabled){BatData bat=battery_packet(aseq);uint32_t bw[BAT_WORDS];bat_encode(bw,&bat);if(!send_words(s,&dst,BAT_PORT,bw,sizeof(bw)))tx_fail++;}
            }
            if(t>=log){DGData d=dg_snapshot(&dg,t,dseq);unsigned fuel=0;int fv=sample(1,&fuel,1000);
                printf("GEAR=%c ADC2=%u PEDAL=%.1f FRESH=%d QUIET=%d ARMED=%d PWM_CMD=%.1f RPM=%u RPM_VALID=%d SPEED=%.2f FUEL=%u FUEL_VALID=%d PULSES=%u DELAYS=%u TX_FAIL=%u MODE=%s\n","PRND"[dg.gear],raw,pedal,fresh,quiet,m.armed,duty,d.rpm,!!(d.mask&DG_RPM),dg_speed(d.rpm),fuel,fv,d.pulses,delays,tx_fail,dry?"DRY":"DRIVE");printf("STATE=%s BTN_RAW=%d BTN_RELEASED=%d BTN_STABLE_RELEASED=%d HALL=%d RELEASE_MS=%.0f QUIET_MS=%.0f MAX_GAP_MS=%.2f ADC_RANGE=%u..%u BLOCK_BTN=%u BLOCK_ADC=%u BLOCK_TIMING=%u BLOCK_PEDAL=%u BLOCK_WHEEL=%u BLOCK_HOLD=%u\n",
                  motor_phase_name(m.phase),physical_button,b,dg.stable_button,h,m.released_since<0?0:(t-m.released_since)*1000,(t-quiet_since)*1000,max_gap*1000,min_raw,max_raw,block[M_BUTTON],block[M_ADC],block[M_TIMING],block[M_PEDAL],block[M_WHEEL],block[M_RELEASE_HOLD]);
                if(soc_enabled){BatData bat=battery_packet(aseq);printf("BATTERY INA_STATE=%s VALID=%d BUS_MV=%u CURRENT_MA=%d SOC_KNOWN=%d SOC_EST=%.3f%%\n",ina_status(),!!(bat.mask&BAT_MEAS),bat.mv,bat.ma,!!(bat.mask&BAT_SOC),(bat.mask&BAT_SOC)?atomic_load(&soc_milli_percent)/1000.0:-1.0);}
                memset(block,0,sizeof(block));max_gap=0;min_raw=255;max_raw=0;log=t+.5;}
        }
        nap(.0005);
    }
    status=0;
done:
    motor_off();atomic_store(&reader_stop,1);
    if(soc_started){atomic_store(&soc_stop,1);pthread_join(soc_thread,NULL);}
    /* Exit terminates a potentially blocked ADC worker. Never join before safe stop. */
    if(!started&&adc>=0)pcf8591_close(adc);
    munmap_device_memory((void*)rio,RIO_LEN);close(s);close(guard);
    puts("VEHICLE_STOPPED GPIO5=0 GPIO6=0 GPIO18=0");return status;
}
