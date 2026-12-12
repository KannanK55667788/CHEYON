#define _POSIX_C_SOURCE 200809L
#ifndef __QNXNTO__
#define PROT_NOCACHE 0
#define MAP_PHYS 0
#endif
#define main hardware_main
#include "../host/bt_gatt_server_v52.c"
#undef main
#include <assert.h>
int main(void){
 uint8_t out[23];
 uint8_t group[]={0x10,5,0,0xff,0xff,0,0x28}, disc[]={8,12,0,13,0,3,0x28};
 assert(att_process(group,sizeof(group),out)==22&&out[4]==21);
 assert(att_process(disc,sizeof(disc),out)==23&&out[2]==12&&out[4]==2&&out[5]==13);
 VTData a={.seq=1,.mask=VT_FUEL|VT_BUS|VT_CUR|VT_ADC0,.ma=-250,.mv=3300,.adc0=100,.fuel=239};
 DGData d={.seq=1,.mask=DG_MASK,.gear=3,.rpm=600,.pulses=123456};
 uint32_t w[VT_WORDS],z[DG_WORDS];vt_encode(w,&a);dg_encode(z,&d);
 phone_ingest(w,sizeof(w),10000);phone_ingest(z,sizeof(z),10000);phone_encode(10000);
 assert(phone_packet[1]==0xff&&phone_packet[2]==3&&phone_packet[3]==94&&phone_packet[4]==39&&phone_packet[5]==100);
 assert(le16(phone_packet+6)==848&&le16(phone_packet+8)==600&&le16(phone_packet+10)==3300&&(int16_t)le16(phone_packet+12)==-250&&le32(phone_packet+14)==123456);
 phone_ingest(z,sizeof(z),10500);phone_encode(10800);assert((phone_packet[1]&(PH_RPM|PH_GEAR|PH_PULSES))==0);
 phone_encode(12600);assert(phone_packet[1]==0);
 uint8_t read[]={0x0a,13,0};assert(att_process(read,sizeof(read),out)==21&&out[0]==0x0b&&out[1]==1);
 uint8_t write[]={0x12,11,0,1,1,2,0,1,0,0,0,0x77,1,0,0,0x58,0x1b,0,0,0x84,3,0,0};
 assert(att_process(write,sizeof(write),out)==1&&out[0]==0x13);assert(att_process(write,sizeof(write),out)==5&&out[4]==0x13);
 uint8_t reject[]={0x12,13,0,1};assert(att_process(reject,sizeof(reject),out)==5&&out[4]==3);
 uint8_t cdisc[]={8,14,0,15,0,3,0x28};assert(att_process(cdisc,sizeof(cdisc),out)==23&&out[2]==14&&out[4]==8&&out[5]==15);
 uint8_t ext[23]={0x12,15,0,1,2,0,0,1,1,0x22,1};assert(att_process(ext,sizeof(ext),out)==1&&out[0]==0x13);
 ext[4]=1;assert(att_process(ext,sizeof(ext),out)==5&&out[4]==0x13);
 uint8_t rdext[]={0x0a,15,0};assert(att_process(rdext,sizeof(rdext),out)==5&&out[4]==2);
 uint8_t md[]={8,16,0,17,0,3,0x28};assert(att_process(md,sizeof(md),out)==23&&out[2]==16&&out[4]==2&&out[5]==17);
 uint8_t mr[]={0x0a,17,0};media_cmd[1]=2;media_cmd[2]=5;assert(att_process(mr,sizeof(mr),out)==5&&out[2]==2&&out[3]==5);assert(att_process(mr,sizeof(mr),out)==5&&out[2]==0);
 require_approval=1;approval_begin();assert(!gate_open());assert(att_process(read,sizeof(read),out)==5&&out[4]==8);assert(att_process(write,sizeof(write),out)==5&&out[4]==8);
 uint8_t byuuid[21]={8,5,0,17,0};memcpy(byuuid+5,phone_uuid,16);assert(att_process(byuuid,sizeof(byuuid),out)==5&&out[4]==8);approval_state=2;assert(gate_open());assert(att_process(read,sizeof(read),out)==21);
 uint8_t dr[]={0x0a,19,0};assert(att_process(dr,sizeof(dr),out)==9);
 approval_state=3;assert(att_process(dr,sizeof(dr),out)==5&&out[4]==8);
 uint8_t dp[23]={0x12,15,0,1,9,1,1,0,20,0,0,0};assert(att_process(dp,sizeof(dp),out)==5&&out[4]==8);
 approval_state=2;assert(att_process(dp,sizeof(dp),out)==5&&out[4]==0x13); /* no receiver socket */
 uint8_t qr[]={0x0a,21,0};query_len=19;query_index=0;query_kind=33;query_at=now_ms();memcpy(query_text,"Avinashi Road, City",19);assert(att_process(qr,sizeof(qr),out)==21&&out[2]==33&&out[4]==0&&out[5]==2);assert(att_process(qr,sizeof(qr),out)==21&&out[4]==1);assert(att_process(qr,sizeof(qr),out)==21&&out[2]==0);
 puts("PASS: V52 ATT discovery, approval, battery percentage, telemetry expiry, document status and fail-closed relay");
}
