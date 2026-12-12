#define _POSIX_C_SOURCE 200809L
#define VN_LOCAL "127.0.0.1"
#define VN_PEER "127.0.0.1"
#include "../galaxy/companion_live.h"
#include <assert.h>
static void put24(uint8_t *p,int32_t v){for(int i=0;i<3;i++)p[i]=(uint8_t)((uint32_t)v>>(8*i));}
int main(void){
 uint8_t p[20]={1,1,0,0,1,2};cp_ingest(p,20,cp_now());assert(cp_connected());
 uint8_t a[20]={1,2,1,0,1,1,0x85,0xff};cp_ingest(a,20,cp_now());assert(cp_weather()&&cp_temp10==-123);
 uint8_t t[20]={1,3,9,0,2};memcpy(t+5,"123456789012345",15);cp_ingest(t,20,cp_now());assert(!cp_string(3)[0]);t[3]=1;memset(t+5,0,15);memcpy(t+5," Main St",8);cp_ingest(t,20,cp_now());assert(!strcmp(cp_string(3),"123456789012345 Main St"));
 uint8_t r[20]={1,8,10,0,2,2};put24(r+6,440000);put24(r+9,3040000);put24(r+12,440040);put24(r+15,3040040);assert(cp_valid(r,20,0));cp_ingest(r,20,cp_now());assert(cp_route_n==0);r[3]=1;r[5]=1;put24(r+6,440080);put24(r+9,3040000);cp_ingest(r,20,cp_now());assert(cp_route_n==3&&cp_route[0].lat==11&&cp_route[0].lon==76);
 r[2]=11;r[3]=1;cp_ingest(r,20,cp_now());assert(cp_route_n==3);r[3]=0;r[5]=1;assert(!cp_valid(r,20,0));
 uint8_t z[20]={1,8,12,0,3,2};put24(z+6,440000);put24(z+9,3040000);put24(z+12,440040);put24(z+15,3040040);cp_ingest(z,20,cp_now());assert(cp_route_n==0);z[3]=2;z[5]=1;cp_ingest(z,20,cp_now());assert(cp_route_n==0);z[3]=0;z[5]=2;cp_ingest(z,20,cp_now());z[3]=1;cp_ingest(z,20,cp_now());assert(cp_route_n==5);
 p[5]=3;cp_ingest(p,20,cp_now());assert(cp_link==3&&!cp_connected()&&cp_route_n==0);
 p[5]=0;cp_ingest(p,20,cp_now());assert(!cp_connected()&&!cp_weather()&&cp_route_n==0&&!cp_string(3)[0]);
 puts("PASS: signed temperature, fragmented text, bounded atomic route, disconnect invalidation");cp_poll();cp_close();return 0;
}
