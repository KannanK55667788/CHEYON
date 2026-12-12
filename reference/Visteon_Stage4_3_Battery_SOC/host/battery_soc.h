#ifndef BATTERY_SOC_H
#define BATTERY_SOC_H
/* Included only in host controller. I2C transactions belong to ADC worker.
 * A separate worker integrates measurements and checkpoints; never writes GPIO. */
#include "battery_wire.h"
#include "soc_logic.h"
#include <devctl.h>
#include <hw/i2c.h>
#ifndef SOC_PATH
#define SOC_PATH "/var/data/config/battery_soc_v43.dat"
#endif
static double capacity_ah,shunt_ohm;
static int discharge_sign,soc_enabled,soc_full,known,ina_configured;
static double remain_ah;
static _Atomic uint64_t battery_sample,soc_sample;
static _Atomic int soc_stop,ina_state;
static _Atomic unsigned soc_milli_percent;
static const char *ina_status(void){switch(atomic_load(&ina_state)){case 1:return "CONFIG_RETRY";case 2:return "READ_ERROR";case 3:return "WAIT_CONVERSION";case 4:return "RANGE_ERROR";case 5:return "OK";default:return "STARTING";}}
static int number_env(const char *s,double *out){char *e; if(!s||!*s)return 0;*out=strtod(s,&e);return !*e&&isfinite(*out);}
static int soc_save(int clean){
 FILE *f=fopen(SOC_PATH ".tmp","w");if(!f)return -1;
 int ok=fprintf(f,"V43 %.9f %.9f %d %.12f %d %d\n",capacity_ah,shunt_ohm,discharge_sign,remain_ah,known,clean)>0;
 if(fflush(f)||fsync(fileno(f)))ok=0;
 if(fclose(f))ok=0;
 if(!ok||rename(SOC_PATH ".tmp",SOC_PATH)){unlink(SOC_PATH ".tmp");return -1;}return 0;
}
static int soc_prepare(int dry){
 const char *cap=getenv("BATTERY_AH"),*sh=getenv("BATTERY_SHUNT_OHM"),*sign=getenv("BATTERY_DISCHARGE_SIGN"),*full=getenv("BATTERY_FULL");
 if(!cap&&!sh&&!sign&&!full)return 0;
 double ds=0;
 if(!number_env(cap,&capacity_ah)||capacity_ah<=0||capacity_ah>1000||!number_env(sh,&shunt_ohm)||shunt_ohm<=0||shunt_ohm>1||!number_env(sign,&ds)||(ds!=1&&ds!=-1)||(full&&strcmp(full,"1"))||(full&&!dry)){
  fprintf(stderr,"Battery config invalid: BATTERY_AH, BATTERY_SHUNT_OHM, BATTERY_DISCHARGE_SIGN (+1 or -1); BATTERY_FULL=1 only with dry-run\n");return -1;}
 discharge_sign=(int)ds;soc_enabled=1;soc_full=full!=NULL;
 remain_ah=0;known=0;
 if(soc_full){remain_ah=capacity_ah;known=1;}
 else {FILE *f=fopen(SOC_PATH,"r");if(f){double cap0,sh0,rem;int s0,k0,c0;char extra;
  int n=fscanf(f,"V43 %lf %lf %d %lf %d %d %c",&cap0,&sh0,&s0,&rem,&k0,&c0,&extra);fclose(f);
  if(n==6&&fabs(cap0-capacity_ah)<1e-8&&fabs(sh0-shunt_ohm)<1e-8&&s0==discharge_sign&&rem>=0&&rem<=capacity_ah&&k0==1&&c0==1){remain_ah=rem;known=1;}}}
 /* Mark dirty before any drive; if crash or storage failure, never silently resume. */
 if(soc_save(0)){known=0;fprintf(stderr,"SOC state storage unavailable\n");return -1;}
 printf("BATTERY_CONFIG AH=%.3f SHUNT=%.4f SIGN=%d ANCHOR=%s\n",capacity_ah,shunt_ohm,discharge_sign,known?(soc_full?"USER_CONFIRMED_FULL":"RESTORED_ESTIMATE"):"UNKNOWN");return 0;
}
static int ina_reg(int fd,unsigned reg,uint16_t *v){
 struct {i2c_sendrecv_t hdr;uint8_t data[2];} m={0};
 m.hdr.slave.addr=0x40;m.hdr.slave.fmt=I2C_ADDRFMT_7BIT;m.hdr.stop=1;m.hdr.send_len=1;m.data[0]=reg;
 if(devctl(fd,DCMD_I2C_SENDRECV,&m,sizeof(m.hdr)+1,NULL)!=EOK)return -1;
 struct timespec pause={0,2000000};nanosleep(&pause,NULL);
 memset(&m,0,sizeof(m));m.hdr.slave.addr=0x40;m.hdr.slave.fmt=I2C_ADDRFMT_7BIT;m.hdr.stop=1;m.hdr.recv_len=2;
 if(devctl(fd,DCMD_I2C_SENDRECV,&m,sizeof(m.hdr)+2,NULL)!=EOK)return -1;
 *v=((uint16_t)m.data[0]<<8)|m.data[1];return 0;
}
static int ina_setup(int fd){
 uint16_t cfg;if(ina_reg(fd,0,&cfg))return -1;
 if(cfg==0x3fff)return 0; /* continuous shunt+bus, 128-sample averages */
 if(cfg!=0x399f)return -1; /* refuse unexpected config */
 struct {i2c_send_t hdr;uint8_t data[3];} m={0};m.hdr.slave.addr=0x40;m.hdr.slave.fmt=I2C_ADDRFMT_7BIT;m.hdr.stop=1;m.hdr.len=3;m.data[0]=0;m.data[1]=0x3f;m.data[2]=0xff;
 if(devctl(fd,DCMD_I2C_SEND,&m,sizeof(m.hdr)+3,NULL)!=EOK)return -1;
 return ina_reg(fd,0,&cfg)||cfg!=0x3fff?-1:0;
}
static void battery_read(int fd){
 double start=now();uint16_t cfg,raw,bus;
 if(!ina_configured){ina_configured=ina_setup(fd)==0;atomic_store(&ina_state,ina_configured?3:1);return;}
 if(ina_reg(fd,0,&cfg)||cfg!=0x3fff||ina_reg(fd,1,&raw)||ina_reg(fd,2,&bus)){ina_configured=0;atomic_store(&ina_state,2);return;}
 if((bus&1u)||now()-start>.10){atomic_store(&ina_state,4);return;}
 if(!(bus&2u)){atomic_store(&ina_state,3);return;}
 int val=raw>=0x8000u?(int)raw-65536:(int)raw;
 if(abs(val)>=32000){atomic_store(&ina_state,4);return;}
 double current_ma=discharge_sign*val*.01/shunt_ohm;
 unsigned mv=(bus>>3)*4u;if(!isfinite(current_ma)||fabs(current_ma)>10000||!mv||mv>32764){atomic_store(&ina_state,4);return;}
 int ma=(int)lround(current_ma);atomic_store(&ina_state,5);
 atomic_store(&battery_sample,((uint64_t)th_ms(now())<<32)|((uint64_t)(ma+10000)<<16)|mv);
}
static void *soc_worker(void *unused){
 (void)unused;uint64_t prev=0;uint32_t last_ms=0;double last_i=0,started=now(),last_good=started,next_save=started+10;
 int got=0;
 while(!atomic_load(&soc_stop)){
  double t=now();uint64_t v=atomic_load(&battery_sample);uint32_t ms=(uint32_t)(v>>32);
  if(v&&v!=prev&&(uint32_t)(th_ms(t)-ms)<=1000){
   double i=((int)((v>>16)&65535u)-10000)/1000.0;
   if(got){double dt=(uint32_t)(ms-last_ms)/1000.0;if(dt>0&&dt<=1.0&&known)remain_ah=soc_integrate(remain_ah,capacity_ah,last_i,i,dt);else if(dt>1.0)known=0;}
   else if(t-started>2.0)known=0;
   got=1;last_ms=ms;last_i=i;last_good=t;prev=v;
  }
  if(t-last_good>(got?1.0:2.0))known=0;
  if(known&&got&&t-last_good<=1.0){atomic_store(&soc_milli_percent,(unsigned)lround(100000*remain_ah/capacity_ah));atomic_store(&soc_sample,((uint64_t)last_ms<<32)|0x10000u|(unsigned)lround(1000*remain_ah/capacity_ah));}
  else atomic_store(&soc_sample,0);
  if(t>=next_save){if(soc_save(0)){known=0;atomic_store(&soc_sample,0);}next_save=t+10;}

  struct timespec p={0,20000000};nanosleep(&p,NULL);
 }
 atomic_store(&soc_sample,0);
 if(!got||now()-last_good>1.0)known=0;
 if(soc_save(1))fprintf(stderr,"SOC clean checkpoint failed\n");
 return NULL;
}
static BatData battery_packet(unsigned seq){
 BatData b={.seq=seq};uint64_t v=atomic_load(&battery_sample),s=atomic_load(&soc_sample);uint32_t t=th_ms(now());
 if(v&&(uint32_t)(t-(uint32_t)(v>>32))<=1000){b.mask=BAT_MEAS;b.ma=(int)((v>>16)&65535u)-10000;b.mv=v&65535u;
 if((s&0x10000u)&&(uint32_t)(t-(uint32_t)(s>>32))<=1000){b.mask|=BAT_SOC;b.soc10=s&65535u;}}
 return b;
}
#endif
