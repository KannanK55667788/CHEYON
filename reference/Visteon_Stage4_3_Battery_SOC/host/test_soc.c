#include <stdio.h>
#include <assert.h>
#include "soc_logic.h"
#include "battery_wire.h"
int main(void){
 double r=15;for(int i=0;i<3600;i++)r=soc_integrate(r,15,1,1,1);
 assert(fabs(r-14)<1e-9);double slow=soc_integrate(15,15,.5,.5,3600),fast=soc_integrate(15,15,2,2,3600);
 assert(fast<slow);assert(soc_integrate(0,15,1,1,1)==0);assert(soc_integrate(15,15,-1,-1,1)==15);
 assert(fabs(soc_integrate(14,15,-1,-1,3600)-15)<1e-9);
 BatData b={1,BAT_MEAS|BAT_SOC,500,3200,933},out;uint32_t w[BAT_WORDS];bat_encode(w,&b);assert(!bat_decode(&out,w)&&out.soc10==933&&out.ma==500);
 b.mask=BAT_SOC;bat_encode(w,&b);assert(bat_decode(&out,w));b.mask=BAT_MEAS|BAT_SOC;b.soc10=1001;bat_encode(w,&b);assert(bat_decode(&out,w));b.mask=BAT_MEAS;b.soc10=0;b.ma=-200;bat_encode(w,&b);assert(!bat_decode(&out,w)&&out.ma==-200&&!(out.mask&BAT_SOC));
 puts("PASS coulomb integration, increased current drains faster, charge sign, clamps, battery packet and invalid masks");return 0;
}
