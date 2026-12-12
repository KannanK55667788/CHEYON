#ifndef HORN_WIRE_H
#define HORN_WIRE_H
#include <stdint.h>
#include <arpa/inet.h>
#define HORN_PORT 18106
#define HORN_MAGIC 0x484f5231u
static inline void horn_encode(uint32_t w[2],unsigned active){w[0]=htonl(HORN_MAGIC);w[1]=htonl(active?1u:0u);}
static inline int horn_decode(const uint32_t w[2]){uint32_t a=ntohl(w[1]);return ntohl(w[0])==HORN_MAGIC&&a<=1?(int)a:-1;}
#endif
