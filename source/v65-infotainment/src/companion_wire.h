#ifndef COMPANION_WIRE_H
#define COMPANION_WIRE_H
#include <stdint.h>
#include <stddef.h>
#define CP_PORT 5110
#define CP_SIZE 20
#define CP_MAX_PARTS 8
#define CP_LINK 1
#define CP_TEMP 2
#define CP_ROAD 3
#define CP_TITLE 4
#define CP_ARTIST 5
#define CP_MEDIA 6
#define CP_POS 7
#define CP_ROUTE 8
#define CP_ROUTE_MAX 128
static inline int32_t cp_i24(const uint8_t *p){uint32_t u=p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16);return (int32_t)(u&0x800000u?u|0xff000000u:u);}
static inline unsigned cp_u16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static inline uint32_t cp_u32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline int cp_valid(const uint8_t *p,size_t n,int host){
    if(n!=20||p[0]!=1||p[1]<1||p[1]>8||!p[4]||p[4]>(p[1]==CP_ROUTE?CP_ROUTE_MAX/2:CP_MAX_PARTS)||p[3]>=p[4])return 0;
    if(p[1]==CP_ROUTE){unsigned count=p[5];if(count>2||(!count&&(p[3]||p[4]!=1))||(p[3]+1<p[4]&&count!=2))return 0;for(unsigned i=0;i<count;i++){int32_t lat=cp_i24(p+6+6*i),lon=cp_i24(p+9+6*i);if(lat< -3400000||lat>3400000||lon< -7200000||lon>7200000)return 0;}return 1;}
    if(p[1]==CP_LINK)return host&&p[3]==0&&p[4]==1&&p[5]<=4;
    if(p[1]>=CP_ROAD&&p[1]<=CP_ARTIST){for(int i=5;i<20;i++)if(p[i]&&(p[i]<32||p[i]>126))return 0;return 1;}
    if(p[3]||p[4]!=1||p[5]>1)return 0;
    if(p[1]==CP_TEMP)return !p[5]||((int16_t)cp_u16(p+6)>=-900&&(int16_t)cp_u16(p+6)<=700);
    if(p[1]==CP_MEDIA)return p[6]<=1&&cp_u32(p+7)<=86400&&cp_u32(p+11)<=86400;
    if(p[1]==CP_POS)return !p[5]||((int32_t)cp_u32(p+6)>=-85000000&&(int32_t)cp_u32(p+6)<=85000000&&(int32_t)cp_u32(p+10)>=-180000000&&(int32_t)cp_u32(p+10)<=180000000&&cp_u16(p+14)<1440);
    return 0;
}
#endif
