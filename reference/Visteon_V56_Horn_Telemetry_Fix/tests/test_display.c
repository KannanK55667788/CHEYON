#include <assert.h>
#include <stdio.h>
#include "../galaxy/telemetry_display.h"
#include "../galaxy/horn_wire.h"
int main(void){
    DisplayRpm s={0};assert(!dr_valid(&s,0));dr_update(&s,1,1,120);assert(!dr_valid(&s,1));dr_update(&s,1.1,1,130);assert(dr_valid(&s,1.1)&&s.value==130);
    dr_update(&s,1.2,0,0);assert(dr_valid(&s,2)&&dr_held(&s,2,0)&&s.value==130);assert(!dr_valid(&s,4.2));
    dr_update(&s,4.3,1,200);assert(!dr_valid(&s,4.3));dr_update(&s,4.4,0,0);dr_update(&s,4.5,1,200);assert(!dr_valid(&s,4.5));dr_update(&s,4.6,1,0);assert(dr_valid(&s,4.6)&&s.value==0&&!dr_held(&s,4.6,1));
    uint32_t w[2];horn_encode(w,1);assert(horn_decode(w)==1);horn_encode(w,0);assert(horn_decode(w)==0);w[1]=htonl(2);assert(horn_decode(w)==-1);w[0]=0;assert(horn_decode(w)==-1);puts("DISPLAY_CACHE_AND_HORN_WIRE_PASS");
}
