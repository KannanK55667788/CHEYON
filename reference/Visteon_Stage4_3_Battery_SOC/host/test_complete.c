#include <assert.h>
#include <stdio.h>
#include "digital_logic.h"
#include "motor_logic.h"
#include "vehicle_wire.h"
static void test_polarity(int active_high){
 DGState d; MotorState m={.released_since=-1}; double t=0;
 int idle=active_high?0:1, pressed=!idle;
 dg_init(&d,t,dg_button_level(idle,active_high),1);
 for(unsigned g=1;g<=4;g++){
   for(int i=0;i<100;i++){t+=.001;int b=dg_button_level(pressed,active_high);dg_step(&d,t,b,1);assert(motor_step(&m,t,d.gear,b&&d.stable_button,1,1,0,0)==0&&!m.armed);}
   assert(d.gear==g%4);
   for(int i=0;i<2400;i++){t+=.001;int b=dg_button_level(idle,active_high);dg_step(&d,t,b,1);assert(motor_step(&m,t,d.gear,b&&d.stable_button,1,1,i>=2000,0)==0);}
   assert(m.armed==(g==1||g==3));
   double cap=g==1?25:g==3?50:0;
   assert(motor_step(&m,t+.001,d.gear,1,1,1,1,100)==cap);
   assert(motor_step(&m,t+.002,d.gear,0,1,1,1,100)==0&&!m.armed);
 }
 /* A button held at process startup must not select a gear. */
 dg_init(&d,0,dg_button_level(pressed,active_high),1);
 for(int i=1;i<200;i++)dg_step(&d,i*.001,dg_button_level(pressed,active_high),1);
 assert(d.gear==0);
}
int main(void){
 test_polarity(0);test_polarity(1);
 puts("PASS active-high and active-low button, press/release, PRND, both duty caps, held-at-start");
 DGState d; dg_init(&d,0,1,1);
 double t=0;
 for(unsigned g=1;g<=4;g++){
   for(int i=0;i<100;i++){t+=.001;dg_step(&d,t,0,1);}
   assert(d.gear==g%4);
   for(int i=0;i<100;i++){t+=.001;dg_step(&d,t,1,1);}
 }
 for(int i=0;i<2200;i++){t+=.001;dg_step(&d,t,1,1);}
 for(int j=0;j<3;j++)for(int i=0;i<100;i++){t+=.001;dg_step(&d,t,1,i>=10);}
 DGData z=dg_snapshot(&d,t,1),q;assert(z.rpm==600 && z.pulses==3 && (z.mask&DG_RPM));
 uint32_t w[DG_WORDS];dg_encode(w,&z);assert(!dg_decode(&q,w)&&q.rpm==600&&q.gear==0);
 assert(fabs(dg_speed(q.rpm)-8.4823)<.001);
 VTData v={1,VT_ADC0|VT_FUEL|VT_ACCEL,0,0,70,160,128},a;
 uint32_t vw[VT_WORDS];vt_encode(vw,&v);assert(!vt_decode(&a,vw)&&a.accel==128&&a.fuel==160&&a.mask==0x1c);
 MotorState m={.released_since=-1};assert(motor_step(&m,0,3,1,1,1,1,0)==0);motor_step(&m,.4,3,1,1,1,1,0);assert(m.armed);
 assert(motor_step(&m,.5,3,1,1,1,0,100)==50);assert(motor_step(&m,.6,3,0,1,1,0,100)==0&&!m.armed);
 assert(motor_step(&m,.7,1,1,1,1,0,100)==0);motor_step(&m,3,1,1,1,1,1,0);motor_step(&m,3.4,1,1,1,1,1,0);assert(m.armed);
 assert(motor_step(&m,3.5,1,1,1,1,0,100)==25);assert(motor_step(&m,3.6,1,1,0,1,0,100)==0);
 /* Reproduce the reported ADC sequence with a released button. */
 MotorState r={.released_since=-1};
 for(int i=0;i<1000;i++)assert(motor_step(&r,i*.001,3,1,1,1,1,pedal_percent(182,0,255))==0);
 assert(r.phase==M_PEDAL&&!r.armed);
 for(int i=1000;i<1600;i++)motor_step(&r,i*.001,3,1,1,1,1,pedal_percent(i%2,0,255));
 assert(r.armed&&r.phase==M_READY);
 assert(motor_step(&r,1.7,3,1,1,1,1,100)==50);
 /* Held button must remain disarmed even with zero pedal. */
 assert(motor_step(&r,1.8,3,0,1,1,1,0)==0&&!r.armed&&r.phase==M_BUTTON);
 for(int i=1801;i<2400;i++)motor_step(&r,i*.001,3,0,1,1,1,0);
 assert(!r.armed&&r.phase==M_BUTTON);
 /* Concurrent release and quiet qualification, no early motor output. */
 for(int i=2400;i<3000;i++)assert(motor_step(&r,i*.001,3,1,1,1,0,0)==0);
 assert(!r.armed&&r.phase==M_WHEEL);
 assert(motor_step(&r,3.0,3,1,1,1,1,0)==0&&r.armed);
 assert(motor_step(&r,3.1,3,1,1,1,1,100)==50);
 assert(motor_step(&r,3.2,3,1,1,0,1,100)==0&&!r.armed&&r.phase==M_TIMING);
 assert(motor_step(&r,3.3,3,1,0,1,1,0)==0&&r.phase==M_ADC);
 assert(motor_step(&r,3.4,0,1,1,1,1,100)==0&&r.phase==M_PARK_NEUTRAL);
 puts("PASS reported ADC sequence, button held, overlapping release and quiet, fault diagnostics");
 puts("PASS PRND debounce, 600 RPM Hall simulation, speed, both cluster packet formats, direction and throttle interlocks");return 0;
}
