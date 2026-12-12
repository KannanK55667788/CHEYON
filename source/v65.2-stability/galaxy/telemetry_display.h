#ifndef TELEMETRY_DISPLAY_H
#define TELEMETRY_DISPLAY_H
/* Display only. Raw packet masks remain authoritative for control. */
typedef struct {unsigned value; double last, candidate_at; unsigned consecutive; int acquired;} DisplayRpm;
static inline int dr_valid(const DisplayRpm *s,double t){return s->acquired&&t>=s->last&&t-s->last<=3.0;}
static inline int dr_held(const DisplayRpm *s,double t,int raw_valid){return dr_valid(s,t)&&(!raw_valid||t-s->last>.75);}
static inline void dr_update(DisplayRpm *s,double t,int valid,unsigned rpm){
    if(!valid){s->consecutive=0;return;}
    if(dr_valid(s,t)){s->value=rpm;s->last=t;s->consecutive=0;return;}
    if(!s->consecutive||t-s->candidate_at>.75||t<s->candidate_at){s->consecutive=1;s->candidate_at=t;return;}
    s->value=rpm;s->last=t;s->acquired=1;s->consecutive=0;
}
#endif
