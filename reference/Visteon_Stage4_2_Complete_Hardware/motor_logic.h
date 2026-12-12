#ifndef MOTOR_LOGIC_H
#define MOTOR_LOGIC_H
#include <math.h>
typedef enum {
 M_PARK_NEUTRAL, M_BUTTON, M_ADC, M_TIMING, M_PEDAL,
 M_RELEASE_HOLD, M_WHEEL, M_READY
} MotorPhase;
typedef struct {int armed,gear;double released_since; MotorPhase phase;} MotorState;
static inline const char *motor_phase_name(MotorPhase p){
 switch(p){
 case M_PARK_NEUTRAL:return "PARK_NEUTRAL";
 case M_BUTTON:return "WAIT_BUTTON_RELEASE";
 case M_ADC:return "ADC_INVALID_OR_STALE";
 case M_TIMING:return "LOOP_DELAY";
 case M_PEDAL:return "WAIT_PEDAL_ZERO";
 case M_RELEASE_HOLD:return "WAIT_RELEASE_HOLD";
 case M_WHEEL:return "WAIT_WHEEL_QUIET";
 case M_READY:return "ARMED";
 default:return "UNKNOWN";
 }
}
static inline void motor_reset(MotorState *m){m->armed=0;m->released_since=-1;}
static inline double pedal_percent(unsigned raw,int lo,int hi){double p=100.0*((double)raw-lo)/(hi-lo);return fmax(0,fmin(100,p));}
static inline double motor_step(MotorState *m,double t,int gear,int button_released,int fresh,int timing_ok,int quiet,double pedal){
 if(gear!=m->gear){m->gear=gear;motor_reset(m);}
 /* Raw button press stops motor immediately. Never arm on held button. */
 if(gear!=1&&gear!=3){motor_reset(m);m->phase=M_PARK_NEUTRAL;return 0;}
 if(!button_released){motor_reset(m);m->phase=M_BUTTON;return 0;}
 if(!fresh||!isfinite(pedal)){motor_reset(m);m->phase=M_ADC;return 0;}
 if(!timing_ok){motor_reset(m);m->phase=M_TIMING;return 0;}
 if(!m->armed){
   if(pedal>3){m->released_since=-1;m->phase=M_PEDAL;return 0;}
   /* Count valid pedal release and stationary interval in parallel.
    * Both must be satisfied at the same instant before arming. */
   if(m->released_since<0)m->released_since=t;
   if(!quiet){m->phase=M_WHEEL;return 0;}
   if(t-m->released_since<.3){m->phase=M_RELEASE_HOLD;return 0;}
   m->armed=1;
 }
 m->phase=M_READY;
 if(pedal<=3)return 0;
 return (pedal-3)/97*(gear==3?50:25);
}
#endif
