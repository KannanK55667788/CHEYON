#ifndef DIGITAL_LOGIC_H
#define DIGITAL_LOGIC_H
#include "digital_wire.h"
#include <math.h>
typedef struct {int raw_button,stable_button,armed,last_hall,have_edge,period_valid;double button_since,last_sample,last_edge,period,bad_until;uint32_t gear,pulses;} DGState;
static inline void dg_init(DGState *s,double t,int button,int hall){*s=(DGState){0};s->raw_button=s->stable_button=button;s->armed=button;s->last_hall=hall;s->button_since=s->last_sample=t;s->bad_until=t+2;}
/* Normalize the physical gear button: logical 1 = released, 0 = pressed. */
static inline int dg_button_level(int physical, int active_high){return active_high ? !physical : !!physical;}
/* Normalized active-low button and active-low Hall input. One Hall pulse per wheel revolution. Polling, not a hardware counter. */
static inline void dg_step(DGState *s,double t,int button,int hall){
    if(t-s->last_sample>.005){s->bad_until=t+2;s->have_edge=s->period_valid=0;}
    s->last_sample=t;
    if(button!=s->raw_button){s->raw_button=button;s->button_since=t;}
    if(button!=s->stable_button&&t-s->button_since>=.05){s->stable_button=button;if(button)s->armed=1;else if(s->armed){s->gear=(s->gear+1)%4;s->armed=0;}}
    if(s->last_hall&&!hall){
        double dt=t-s->last_edge;
        if(!s->have_edge||dt>=.002){
            s->pulses++;
            s->period_valid=s->have_edge&&dt>=.010&&dt<=2;
            if(s->period_valid)s->period=dt;
            s->last_edge=t;s->have_edge=1;
        }
    }
    s->last_hall=hall;
}
static inline DGData dg_snapshot(DGState *s,double t,uint32_t seq){
    DGData d={seq,DG_GEAR,s->gear,0,s->pulses};
    if(t<s->bad_until)return d;
    if(!s->have_edge||t-s->last_edge>=2){d.mask|=DG_RPM;return d;}
    if(s->period_valid){double rpm=60.0/s->period;if(rpm<=DG_MAX_RPM){d.rpm=(uint32_t)lround(rpm);d.mask|=DG_RPM;}}
    return d;
}
#endif
