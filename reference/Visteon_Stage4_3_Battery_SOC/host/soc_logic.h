#ifndef SOC_LOGIC_H
#define SOC_LOGIC_H
#include <math.h>
/* Positive current = discharge. All elapsed times are monotonic seconds. */
static inline double soc_integrate(double remain,double capacity,double prev,double curr,double dt){
 return fmin(capacity,fmax(0,remain-(prev+curr)*.5*dt/3600.0));
}
#endif
