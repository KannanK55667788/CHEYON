#define _POSIX_C_SOURCE 200809L
#define VN_LOCAL "127.0.0.1"
#define VN_PEER "127.0.0.1"
#include "../galaxy/companion_live.h"
#include "../galaxy/cockpit_clock.h"
#include <assert.h>
static void put32(uint8_t *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
int main(void){
 uint8_t link[20]={1,1,0,0,1,2};cp_ingest(link,20,cp_now());
 uint8_t pos[20]={1,7,1,0,1,1};put32(pos+6,11001000);put32(pos+10,76001000);pos[14]=60;pos[16]=3;pos[17]=90;pos[19]=1;
 assert(cp_valid(pos,20,0));cp_ingest(pos,20,cp_now());assert(cp_location()&&cp_pos_paused&&cp_pos_wheel&&cp_heading_valid&&cp_heading==90&&cp_lat==11.001);
 pos[16]=2;pos[19]=0;cp_ingest(pos,20,cp_now());assert(cp_location()&&!cp_pos_paused&&cp_pos_wheel&&!cp_heading_valid);
 pos[5]=0;cp_ingest(pos,20,cp_now());assert(!cp_location());
 uint8_t text[20]={1,3,7,0,1};memcpy(text+5,"Avinashi Road",13);cp_ingest(text,20,cp_now());assert(!strcmp(cp_string(CP_ROAD),"Avinashi Road"));
 uint32_t c[2]={htonl(CLOCK_MAGIC),htonl(15*3600+38*60+12)};unsigned sec=0;char out[16];assert(cockpit_clock_decode(c,8,&sec)&&cockpit_clock_format(sec,out,sizeof out)&&!strcmp(out,"15:38"));assert(!cockpit_clock_decode(c,7,&sec));c[1]=htonl(86400);assert(!cockpit_clock_decode(c,8,&sec));
 clock_seconds=86399;clock_received=cp_now()-2;assert(cockpit_clock_label(out,sizeof out)&&!strcmp(out,"00:00"));clock_received=cp_now()-6;assert(!cockpit_clock_label(out,sizeof out));
 puts("PASS: paused/active/invalid position, heading, V51 compatibility, road text, local clock validation/midnight/staleness");return 0;
}
