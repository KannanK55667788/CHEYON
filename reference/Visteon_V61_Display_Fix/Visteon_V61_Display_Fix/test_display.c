#include <assert.h>
#include <stdio.h>
#include "telemetry_display.h"
int main(void) {
    DisplayRpm s = {0};
    assert(!dr_valid(&s,0));
    dr_update(&s,1,1,0); dr_update(&s,1.1,1,0);
    assert(dr_valid(&s,1.1) && s.value==0);
    dr_update(&s,1.2,0,0);
    assert(dr_valid(&s,3.2) && s.value==0 && !dr_held(&s,3.2,0));
    assert(!dr_valid(&s,4.2));
    dr_update(&s,4.3,1,1200); dr_update(&s,4.4,1,1250);
    assert(dr_valid(&s,4.4) && s.value==1250 && !dr_held(&s,4.4,1));
    dr_update(&s,4.5,0,0);
    assert(dr_held(&s,5.0,0) && s.value==1250);
    assert(!dr_valid(&s,7.5));
    dr_update(&s,7.6,1,0); dr_update(&s,7.7,1,0);
    assert(dr_valid(&s,7.7) && s.value==0 && !dr_held(&s,7.7,1));
    puts("V61_DISPLAY_TEST_PASS: stable cached zero, moving stale indication, timeout, recovery");
}
