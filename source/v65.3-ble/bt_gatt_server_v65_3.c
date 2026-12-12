
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include "voice_wifi.h"

#define UART_BASE 0x107D50C000ULL
#define UART_SIZE 0x1000

#define UART_RBR  0x00
#define UART_THR  0x00
#define UART_DLL  0x00
#define UART_DLH  0x04
#define UART_IER  0x04
#define UART_FCR  0x08
#define UART_LCR  0x0C
#define UART_MCR  0x10
#define UART_LSR  0x14
#define UART_MSR  0x18

#define LSR_DR    0x01
#define LSR_THRE  0x20
#define LSR_TEMT  0x40
#define MSR_CTS   0x10

#define UART_CLOCK 96000000U
#define BAUD_RATE  115200U

static volatile uint32_t *uart;
static int uart_fault;

/* 32-bit hardware register access */

static uint32_t reg_read(unsigned int offset)
{
    return uart[offset / 4];
}

static void reg_write(unsigned int offset,
                      uint32_t value)
{
    uart[offset / 4] = value;
}

/* V65.2 drain incoming UART bytes even while waiting for TX. No change to approval, baud or hardware flow-control settings. */
#define RX_RING_SIZE 16384u
static uint8_t rx_ring[RX_RING_SIZE];
static unsigned rx_head,rx_tail,rx_high_water;
static uint32_t rx_lsr;
static int uart_rx_pump(void){
    if(uart_fault)return 0;
    for(unsigned i=0;i<RX_RING_SIZE;i++){
        rx_lsr=reg_read(UART_LSR);
        if(rx_lsr&0x1E){uart_fault=1;fprintf(stderr,"UART error: 0x%02X\n",(unsigned)(rx_lsr&0x1E));return 0;}
        if(!(rx_lsr&LSR_DR))return 1;
        unsigned next=(rx_head+1)%RX_RING_SIZE;
        if(next==rx_tail){uart_fault=1;fputs("UART software RX ring full; resync required\n",stderr);return 0;}
        rx_ring[rx_head]=(uint8_t)reg_read(UART_RBR);rx_head=next;
        unsigned used=(rx_head+RX_RING_SIZE-rx_tail)%RX_RING_SIZE;
        if(used>rx_high_water)rx_high_water=used;
    }
    return 1;
}

/* Monotonic timeout handling */

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);

    return (uint64_t)ts.tv_sec * 1000ULL
         + ts.tv_nsec / 1000000ULL;
}

static void short_sleep(void)
{
    struct timespec ts = {0, 100000};
    nanosleep(&ts, NULL);
}

static int wait_register(unsigned int offset,
                         uint32_t mask,
                         unsigned int timeout)
{
    uint64_t deadline = now_ms() + timeout;

    while (now_ms() < deadline)
    {
        if (!uart_rx_pump()) return 0;
        if ((((offset==UART_LSR)?rx_lsr:reg_read(offset)) & mask) == mask)
            return 1;

        short_sleep();
    }

    return 0;
}

/* Configure UART for 115200 baud, 8N1 */

static int uart_init(void)
{
    unsigned int divisor =
        (UART_CLOCK + BAUD_RATE * 8U)
        / (BAUD_RATE * 16U);

    reg_write(UART_LCR, 0x03);
    reg_write(UART_IER, 0x00);

    /* Enable divisor latch access */
    reg_write(UART_LCR, 0x83);

    reg_write(UART_DLL, divisor & 0xFF);
    reg_write(UART_DLH, (divisor >> 8) & 0xFF);

    unsigned int actual_divisor =
        (reg_read(UART_DLL) & 0xFF)
        | ((reg_read(UART_DLH) & 0xFF) << 8);

    /* Disable divisor latch; select 8N1 */
    reg_write(UART_LCR, 0x03);

    if (actual_divisor != divisor)
    {
        printf("ERROR: Divisor readback mismatch\n");
        return 0;
    }

    /* BCM7271 UART: 32-byte FIFO, RX trigger 8 bytes (01).
       Enable automatic RTS/CTS, retaining manual CTS checks in TX. */
    reg_write(UART_FCR, 0x47);
    reg_write(UART_MCR, 0x22);
    if ((reg_read(UART_MCR) & 0x22u) != 0x22u) {
        fprintf(stderr,"V65.3 UART AFE readback failed; refusing startup\n");
        return 0;
    }
    printf("V65.3 UART_AUTO_FLOW=ON MCR=0x%02X FCR_CONFIG=0x47\n",
           (unsigned)reg_read(UART_MCR));

    printf("Target baud rate : %u\n", BAUD_RATE);
    printf("Clock assumption : %u Hz\n", UART_CLOCK);
    printf("Divisor readback : %u\n", actual_divisor);
    printf("LCR              : 0x%08X\n",
           reg_read(UART_LCR));
    printf("MCR              : 0x%08X\n",
           reg_read(UART_MCR));
    printf("LSR              : 0x%08X\n",
           reg_read(UART_LSR));
    printf("MSR              : 0x%08X\n",
           reg_read(UART_MSR));

    return 1;
}

/* Transmit one byte with flow control */

static int uart_send_byte(uint8_t byte)
{
    if (!wait_register(UART_MSR, MSR_CTS, 1000))
    {
        printf("ERROR: CTS not asserted\n");
        return 0;
    }

    if (!wait_register(UART_LSR, LSR_THRE, 1000))
    {
        printf("ERROR: TX timeout\n");
        return 0;
    }

    reg_write(UART_THR, byte);

    return 1;
}

/* Main HCI diagnostic */


static uint16_t le16(const uint8_t *p)
{
    return p[0] | ((uint16_t)p[1] << 8);
}


static int read_byte(uint8_t *value, uint64_t deadline)
{
    while(now_ms()<deadline){
        if(!uart_rx_pump())return 0;
        if(rx_tail!=rx_head){*value=rx_ring[rx_tail];rx_tail=(rx_tail+1)%RX_RING_SIZE;return 1;}
        short_sleep();
    }
    return 0;
}

/* Send HCI command with optional parameters */

static int hci_cmd(uint16_t opcode,
                   const uint8_t *payload,
                   uint8_t payload_len,
                   uint8_t *response,
                   unsigned int *response_len)
{
    uint8_t header[4] = {
        0x01,
        (uint8_t)(opcode & 0xFF),
        (uint8_t)(opcode >> 8),
        payload_len
    };

    for (unsigned int i = 0; i < 4; i++)
    {
        if (!uart_send_byte(header[i]))
            goto failed;
    }

    for (unsigned int i = 0;
         i < payload_len; i++)
    {
        if (!uart_send_byte(payload[i]))
            goto failed;
    }

    uint64_t deadline = now_ms() + 5000;

    while (now_ms() < deadline)
    {
        uint8_t type, event, len;

        if (!read_byte(&type, deadline))
            goto failed;

        /* Broadcom empty packet after firmware launch */
        if (type == 0x00)
        {
            printf("Broadcom empty packet ignored\n");
            continue;
        }

        if (type != 0x04)
        {
            printf("Unexpected HCI packet: %02X\n",
                   type);
            goto failed;
        }

        if (!read_byte(&event, deadline) ||
            !read_byte(&len, deadline))
            goto failed;

        for (unsigned int i = 0; i < len; i++)
        {
            if (!read_byte(&response[i], deadline))
                goto failed;
        }

        /* Command Complete event */

        if (event == 0x0E && len >= 4)
        {
            uint16_t returned_opcode =
                le16(&response[1]);

            if (returned_opcode != opcode)
                continue;

            if (response[3] != 0)
            {
                printf("HCI opcode 0x%04X:"
                       " status 0x%02X\n",
                       opcode, response[3]);

                return 0;
            }

            if (response[0] == 0)
            {
                printf("No HCI command credits\n");
                return 0;
            }

            *response_len = len;

            return 1;
        }

        /* Command Status event */

        if (event == 0x0F && len >= 4)
        {
            uint16_t returned_opcode =
                le16(&response[2]);

            if (returned_opcode == opcode &&
                response[0] != 0)
            {
                printf("Command status error:"
                       " 0x%02X\n", response[0]);

                return 0;
            }
        }
    }

failed:

    printf("HCI command 0x%04X failed"
           " or timed out\n", opcode);

    return 0;
}


static int send_command(
    uint16_t opcode,
    const uint8_t *payload,
    uint8_t size,
    const char *name)
{
    uint8_t response[256];
    unsigned int len = 0;

    printf("%-28s : ", name);
    fflush(stdout);

    if (!hci_cmd(opcode, payload, size,
                 response, &len))
    {
        printf("FAILED\n");
        return 0;
    }

    printf("SUCCESS\n");
    return 1;
}



/* Visteon experimental GATT server.
 * Single connection, default ATT MTU of 23 bytes.
 */

#define ATT_MTU 23

static unsigned int acl_capacity;
static unsigned int acl_credits;

static uint8_t direction = 0;
static uint8_t fuel = 72;
static uint8_t nav_packet[20] = {1};
static int have_seq;
static uint32_t last_seq;
static int nav_socket = -1, media_cmd_fd=-1;
static uint8_t media_cmd[4]={1,0,0,0};
static uint64_t media_cmd_at;
static uint16_t media_cmd_seq;
static int require_approval, approval_state=2;
static uint32_t approval_nonce;
static uint64_t approval_deadline;
static unsigned companion_count[9];
static int doc_fd=-1;
static uint8_t doc_status[8]={1,0};
static uint16_t doc_id;
static int doc_active;
static uint8_t query_text[90],query_value[20]={1};
static unsigned query_len,query_index,query_kind,query_seq;
static uint64_t query_at;
static int gate_open(void){return !require_approval||approval_state==2;}
static void approval_begin(void){
    approval_state=require_approval?3:2;doc_active=0;query_len=query_index=0;memset(doc_status,0,sizeof doc_status);doc_status[0]=1;
    approval_nonce=(uint32_t)(now_ms() ^ ((uint64_t)getpid()<<11)); /* session correlation, NOT a secret */
    approval_deadline=now_ms()+60000;
}
static void bt_state(const char *state);

static int media_cmd_open(void){
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return 0;struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof(a);
#endif
    a.sin_family=AF_INET;a.sin_port=htons(5111);a.sin_addr.s_addr=inet_addr("192.168.100.1");int f=fcntl(fd,F_GETFL,0);
    if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0||bind(fd,(struct sockaddr*)&a,sizeof(a))<0){close(fd);return 0;}media_cmd_fd=fd;return 1;
}
static void media_cmd_poll(int connected){
    if(media_cmd_fd<0)return;
    for(int i=0;i<16;i++){uint8_t p[94];struct sockaddr_in a={0};socklen_t al=sizeof(a);ssize_t n=recvfrom(media_cmd_fd,p,sizeof(p),0,(struct sockaddr*)&a,&al);if(n<0){if(errno==EINTR)continue;break;}
        if(!connected||a.sin_family!=AF_INET||a.sin_addr.s_addr!=inet_addr("192.168.100.3")||n<2||p[0]!=1)continue;
        if(n==6&&(p[1]==10||p[1]==11)&&require_approval&&approval_state==3&&now_ms()<approval_deadline){
            uint32_t nonce=(uint32_t)p[2]|((uint32_t)p[3]<<8)|((uint32_t)p[4]<<16)|((uint32_t)p[5]<<24);
            if(nonce==approval_nonce){approval_state=p[1]==10?2:4;printf("PHONE_APPROVAL state=%d\n",approval_state);bt_state("CONNECTED");}
            continue;
        }
        if(n>=4&&n<=93&&p[1]>=33&&p[1]<=35&&require_approval&&gate_open()){
            unsigned len=p[2];if(len<1||len>90||n!=(ssize_t)(len+3))continue;
            int valid=1;for(unsigned j=3;j<(unsigned)n;j++)if(p[j]<32||p[j]>126)valid=0;if(!valid)continue;
            if(query_len&&now_ms()-query_at<20000)continue;
            memcpy(query_text,p+3,len);query_len=len;query_index=0;query_kind=p[1];query_seq=(query_seq+1)&255;query_at=now_ms();continue;
        }
        if(n!=2||!gate_open()||p[1]<1||p[1]>6)continue;
        if(media_cmd[1]&&now_ms()-media_cmd_at<8000)continue; /* one bounded pending command */
        media_cmd_seq++;media_cmd[1]=p[1];media_cmd[2]=(uint8_t)media_cmd_seq;media_cmd[3]=(uint8_t)(media_cmd_seq>>8);media_cmd_at=now_ms();
    }
    if(require_approval&&approval_state==3&&now_ms()>=approval_deadline){approval_state=4;bt_state("CONNECTED");}
    if(!connected||!gate_open()||now_ms()-media_cmd_at>=8000)media_cmd[1]=0;
    if(!connected||!gate_open()||now_ms()-query_at>=20000)query_len=query_index=0;
}
static const char *peers[] = {"192.168.101.2", "192.168.100.3"};
#define NAV_PORT 5106
#include "companion_wire.h"

#include "vehicle_ble_live.h"

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
           ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

/* Best effort only; never wait for either guest. */
static void publish_to_guests(const uint8_t *p, unsigned port)
{
    static uint64_t next_error_log;
    static unsigned errors;
    if (nav_socket < 0) return;
    for (unsigned i=0; i<2; ++i) {
        struct sockaddr_in dst;
        memset(&dst, 0, sizeof(dst));
#ifdef __QNXNTO__
        dst.sin_len = sizeof(dst);
#endif
        dst.sin_family = AF_INET;
        dst.sin_port = htons(port);
        inet_pton(AF_INET, peers[i], &dst.sin_addr);
        if (sendto(nav_socket,p,20,0,(struct sockaddr *)&dst,sizeof(dst)) != 20){
            int e=errno; errors++;
            uint64_t now=now_ms();
            if(now>=next_error_log){next_error_log=now+10000;
                printf("NAV UDP send failed to %s: %s total=%u\n",peers[i],strerror(e),errors);}
        }
    }
}

/* Separate bounded nonblocking document transport. No document data is sent to GALAXY. */
static int doc_open_socket(void){struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof a;
#endif
    a.sin_family=AF_INET;a.sin_port=htons(5114);a.sin_addr.s_addr=inet_addr("192.168.100.1");int f=socket(AF_INET,SOCK_DGRAM,0);if(f<0)return 0;int flags=fcntl(f,F_GETFL,0);if(flags<0||fcntl(f,F_SETFL,flags|O_NONBLOCK)<0||bind(f,(struct sockaddr*)&a,sizeof a)<0){close(f);return 0;}doc_fd=f;return 1;
}
static void doc_poll(void){if(doc_fd<0)return;for(int i=0;i<16;i++){uint8_t p[9];struct sockaddr_in a={0};socklen_t al=sizeof a;ssize_t n=recvfrom(doc_fd,p,sizeof p,0,(struct sockaddr*)&a,&al);if(n<0)break;if(n==8&&doc_active&&gate_open()&&a.sin_family==AF_INET&&a.sin_addr.s_addr==inet_addr("192.168.100.3")&&a.sin_port==htons(5113)&&p[0]==1&&p[1]<=4&&cp_u16(p+2)==doc_id)memcpy(doc_status,p,8);}}
static int doc_forward(const uint8_t *p){if(doc_fd<0||!require_approval||!gate_open()||p[0]!=1||p[1]!=9||p[2]<1||p[2]>3)return 0;uint16_t id=cp_u16(p+3);if(!id)return 0;
    if(p[2]==1){unsigned size=cp_u32(p+5);if(!size||size>65536||p[13]>4)return 0;if(!doc_active||doc_id!=id){doc_id=id;doc_active=1;memset(doc_status,0,8);doc_status[0]=1;doc_status[2]=p[3];doc_status[3]=p[4];}}
    else if(!doc_active||id!=doc_id)return 0;
    struct sockaddr_in a={0};
#ifdef __QNXNTO__
    a.sin_len=sizeof a;
#endif
    a.sin_family=AF_INET;a.sin_port=htons(5113);a.sin_addr.s_addr=inet_addr("192.168.100.3");return sendto(doc_fd,p,20,0,(struct sockaddr*)&a,sizeof a)==20;
}
static int gateway_open(void)
{
    nav_socket=socket(AF_INET,SOCK_DGRAM,0);
    if (nav_socket < 0) return 0;
    int flags=fcntl(nav_socket,F_GETFL,0);
    if (flags<0 || fcntl(nav_socket,F_SETFL,flags|O_NONBLOCK)<0) {
        close(nav_socket); nav_socket=-1; return 0;
    }
    return 1;
}

static int accept_nav(const uint8_t *p)
{
    uint32_t seq=le32(p+4);
    uint32_t delta=seq-last_seq;
    if (p[0]!=1 || p[1]>3 || p[2]>8 || p[3]!=0 ||
        le32(p+8)>10000000U || le32(p+12)>10000000U ||
        le32(p+16)>604800U || (p[1]==1 && p[2]==0)) return 0;
    if (have_seq && (delta==0 || delta>=0x80000000U)) return 0;
    memcpy(nav_packet,p,20);
    have_seq=1; last_seq=seq;
    static uint64_t next_nav_log;
    uint64_t log_now=now_ms();
    if(log_now>=next_nav_log){
    next_nav_log=log_now+5000;
    printf("NAV V50: seq=%lu state=%u maneuver=%u turn=%lu m trip=%lu m eta=%lu s\n",
        (unsigned long)seq,(unsigned)p[1],(unsigned)p[2],
        (unsigned long)le32(p+8),(unsigned long)le32(p+12),(unsigned long)le32(p+16));
    }
    publish_to_guests(nav_packet,NAV_PORT);
    return 1;
}

static uint8_t device_name[] = "VISTEON-QNX";

static uint8_t gap_service[] = {0x00, 0x18};
static uint8_t gatt_service[] = {0x01, 0x18};

static uint8_t name_decl[] = {
    0x02, 0x03, 0x00, 0x00, 0x2A
};

/* Custom 128-bit UUIDs, little endian */

#define UUID_TAIL \
    0x55,0x44,0x33,0x22,0x11,0x34,0x92, \
    0xBC,0x4A,0x56,0x78,0x9A,0xBC,0xDE,0xF0

static uint8_t service_uuid[] = {
    0x01, UUID_TAIL
};

static uint8_t nav_decl[] = {
    0x0A, 0x07, 0x00,
    0x02, UUID_TAIL
};

static uint8_t fuel_decl[] = {
    0x02, 0x09, 0x00,
    0x03, UUID_TAIL
};

static uint8_t nav_uuid[] = {
    0x02, UUID_TAIL
};

static uint8_t fuel_uuid[] = {
    0x03, UUID_TAIL
};

static uint8_t nav_full_decl[] = {0x0A, 0x0B, 0x00, 0x04, UUID_TAIL};
static uint8_t nav_full_uuid[] = {0x04, UUID_TAIL};
static uint8_t phone_decl[] = {0x02, 0x0D, 0x00, 0x05, UUID_TAIL};
static uint8_t phone_uuid[] = {0x05, UUID_TAIL};

static uint8_t cp_decl[] = {0x08, 0x0F, 0x00, 0x09, UUID_TAIL};
static uint8_t cp_uuid[] = {0x09, UUID_TAIL};
static uint8_t cp_value[20];
static uint8_t media_decl[]={0x02,0x11,0x00,0x0A,UUID_TAIL};
static uint8_t media_uuid[]={0x0A,UUID_TAIL};
static uint8_t doc_decl[]={0x02,0x13,0x00,0x0B,UUID_TAIL};
static uint8_t doc_uuid[]={0x0B,UUID_TAIL};
static uint8_t query_decl[]={0x02,0x15,0x00,0x0C,UUID_TAIL};
static uint8_t query_uuid[]={0x0C,UUID_TAIL};
/* Version, 4 IPv4 octets, little-endian port. Never transmit the bridge token. */
static uint8_t voice_decl[]={0x02,0x17,0x00,0x0D,UUID_TAIL};
static uint8_t voice_uuid[]={0x0D,UUID_TAIL};
static uint8_t voice_endpoint[7];
static void voice_endpoint_read(void){struct in_addr ip;memset(voice_endpoint,0,sizeof voice_endpoint);voice_endpoint[0]=1;if(voice_wifi_ipv4(&ip)){memcpy(voice_endpoint+1,&ip.s_addr,4);voice_endpoint[5]=0x9f;voice_endpoint[6]=0x1f;}}
static void query_read(void){memset(query_value,0,sizeof query_value);query_value[0]=1;if(!query_len||now_ms()-query_at>=20000)return;unsigned total=(query_len+14)/15,n=query_len-query_index*15;if(n>15)n=15;query_value[1]=(uint8_t)query_kind;query_value[2]=(uint8_t)query_seq;query_value[3]=(uint8_t)query_index;query_value[4]=(uint8_t)total;memcpy(query_value+5,query_text+query_index*15,n);if(++query_index>=total)query_len=query_index=0;}


typedef struct {
    uint16_t type;
    const uint8_t *uuid128;
    uint8_t *value;
    uint8_t length;
    uint8_t writable;
    uint16_t group_end;
} attribute_t;

/* Array index is the ATT attribute handle. */

static attribute_t db[] = {
    {0},

    /* Generic Access Service */
    {0x2800, NULL, gap_service, 2, 0, 3},
    {0x2803, NULL, name_decl, 5, 0, 0},
    {0x2A00, NULL, device_name, 11, 0, 0},

    /* Generic Attribute Service */
    {0x2800, NULL, gatt_service, 2, 0, 4},

    /* Custom Visteon Service */
    {0x2800, NULL, service_uuid, 16, 0, 23},

    {0x2803, NULL, nav_decl, 19, 0, 0},
    {0, nav_uuid, &direction, 1, 1, 0},

    {0x2803, NULL, fuel_decl, 19, 0, 0},
    {0, fuel_uuid, &fuel, 1, 0, 0},
    {0x2803, NULL, nav_full_decl, 19, 0, 0},
    {0, nav_full_uuid, nav_packet, 20, 1, 0},
    {0x2803, NULL, phone_decl, 19, 0, 0},
    {0, phone_uuid, phone_packet, 20, 0, 0},
    {0x2803, NULL, cp_decl, 19, 0, 0},
    {0, cp_uuid, cp_value, 20, 1, 0},
    {0x2803,NULL,media_decl,19,0,0},
    {0,media_uuid,media_cmd,4,0,0},
    {0x2803,NULL,doc_decl,19,0,0},
    {0,doc_uuid,doc_status,8,0,0},
    {0x2803,NULL,query_decl,19,0,0},
    {0,query_uuid,query_value,20,0,0},
    {0x2803,NULL,voice_decl,19,0,0},
    {0,voice_uuid,voice_endpoint,7,0,0}
};

#define LAST_HANDLE \
    ((unsigned int)(sizeof(db)/sizeof(db[0])-1))

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = v & 0xFF;
    p[1] = v >> 8;
}

/* Obtain ACL transmit buffer capacity */

static int init_acl_buffers(void)
{
    uint8_t r[256];
    unsigned int n = 0;
    unsigned int size;

    if (!hci_cmd(0x2002, NULL, 0, r, &n) ||
        n < 7)
        return 0;

    size = le16(r + 4);
    acl_capacity = r[6];

    /* Some dual-mode controllers use shared buffers. */

    if (acl_capacity == 0)
    {
        if (!hci_cmd(0x1005, NULL, 0, r, &n) ||
            n < 11)
            return 0;

        size = le16(r + 4);
        acl_capacity = le16(r + 7);
    }

    if (size < 27 || acl_capacity == 0)
    {
        printf("Unsupported ACL buffer configuration\n");
        return 0;
    }

    acl_credits = acl_capacity;

    printf("ACL buffer size: %u\n", size);
    printf("ACL buffer count: %u\n", acl_capacity);

    return 1;
}

/* Send an ATT response over HCI ACL and L2CAP */

static int send_att(uint16_t handle,
                    const uint8_t *p,
                    unsigned int n)
{
    uint8_t header[9];

    if (n > ATT_MTU || acl_credits == 0)
        return 0;

    header[0] = 0x02;

    /* First non-flushable ACL packet */
    put16(header + 1, handle & 0x0FFF);
    put16(header + 3, n + 4);
    put16(header + 5, n);
    put16(header + 7, 0x0004);

    for (unsigned int i = 0; i < sizeof(header); i++)
        if (!uart_send_byte(header[i]))
            return 0;

    for (unsigned int i = 0; i < n; i++)
        if (!uart_send_byte(p[i]))
            return 0;

    acl_credits--;

    /* Avoid per-byte disk logging in HCI path. */

    return 1;
}

static unsigned int att_error(
    uint8_t *out, uint8_t op,
    uint16_t handle, uint8_t error)
{
    out[0] = 0x01;
    out[1] = op;
    put16(out + 2, handle);
    out[4] = error;

    return 5;
}

static int valid_range(uint16_t a, uint16_t b)
{
    return a != 0 && a <= b;
}

static unsigned int att_process(
    const uint8_t *p, unsigned int n,
    uint8_t *out)
{
    if (n == 0)
        return 0;

    uint8_t op = p[0];

    uint16_t start = n >= 3 ? le16(p + 1) : 0;
    uint16_t end = n >= 5 ? le16(p + 3) : 0;

    /* Per-transaction synchronous debug printing disabled. */

    /* Exchange MTU */

    if (op == 0x02 && n == 3)
    {
        out[0] = 0x03;
        put16(out + 1, ATT_MTU);
        return 3;
    }

    /* Read By Group Type: service discovery */

    if (op == 0x10 && n == 7)
    {
        if (!valid_range(start, end))
            return att_error(out, op, start, 0x01);

        uint16_t type = le16(p + 5);

        if (type != 0x2800 && type != 0x2801)
            return att_error(out, op, start, 0x10);

        unsigned int used = 2;
        unsigned int entry_size = 0;

        out[0] = 0x11;

        for (unsigned int h = start;
             h <= end && h <= LAST_HANDLE; h++)
        {
            attribute_t *a = &db[h];

            if (a->type != type)
                continue;

            unsigned int size = a->length + 4;

            if (entry_size && size != entry_size)
                break;

            if (used + size > ATT_MTU)
                break;

            entry_size = size;
            out[1] = size;

            put16(out + used, h);
            put16(out + used + 2, a->group_end);

            memcpy(out + used + 4,
                   a->value, a->length);

            used += size;
        }

        if (used == 2)
            return att_error(out, op, start, 0x0A);

        return used;
    }

    /* Read By Type: characteristic discovery */

    if (op == 0x08 && (n == 7 || n == 21))
    {
        if (!valid_range(start, end))
            return att_error(out, op, start, 0x01);

        unsigned int used = 2;
        unsigned int entry_size = 0;

        out[0] = 0x09;

        for (unsigned int h = start;
             h <= end && h <= LAST_HANDLE; h++)
        {
            attribute_t *a = &db[h];

            int match = n == 7 ?
                (a->type != 0 &&
                 a->type == le16(p + 5)) :
                (a->uuid128 &&
                 memcmp(a->uuid128, p + 5, 16) == 0);

            if (!match)
                continue;
            if(a->uuid128 && (h==7||h==9||h==11||h==13||h==15||h==17||h==19||h==21||h==23) && !gate_open())return att_error(out,op,h,0x08);

            if(h==23){if(!require_approval)return att_error(out,op,h,0x08);voice_endpoint_read();}
            unsigned int size = a->length + 2;

            if (entry_size && size != entry_size)
                break;

            if (used + size > ATT_MTU)
                break;

            entry_size = size;
            out[1] = size;

            put16(out + used, h);

            memcpy(out + used + 2,
                   a->value, a->length);

            used += size;
        }

        if (used == 2)
            return att_error(out, op, start, 0x0A);

        return used;
    }

    /* Find Information: descriptor discovery */

    if (op == 0x04 && n == 5)
    {
        if (!valid_range(start, end))
            return att_error(out, op, start, 0x01);

        unsigned int used = 2;
        unsigned int format = 0;

        out[0] = 0x05;

        for (unsigned int h = start;
             h <= end && h <= LAST_HANDLE; h++)
        {
            attribute_t *a = &db[h];

            unsigned int f = a->uuid128 ? 2 : 1;
            unsigned int size = f == 2 ? 18 : 4;

            if ((format && f != format) ||
                used + size > ATT_MTU)
                break;

            format = f;
            out[1] = f;

            put16(out + used, h);

            if (f == 2)
                memcpy(out + used + 2,
                       a->uuid128, 16);
            else
                put16(out + used + 2, a->type);

            used += size;
        }

        if (used == 2)
            return att_error(out, op, start, 0x0A);

        return used;
    }

    /* Read characteristic value */

    if (op == 0x0A && n == 3)
    {
        if (!start || start > LAST_HANDLE)
            return att_error(out, op, start, 0x01);

        if((start==7||start==9||start==11||start==13||start==15||start==17||start==19||start==21||start==23)&&!gate_open())return att_error(out,op,start,0x08);
        if(start==15)return att_error(out,op,start,0x02);
        out[0] = 0x0B;
        if(start==13){phone_poll();phone_encode(now_ms());}
        if(start==17)media_cmd_poll(1);
        if(start==19)doc_poll();
        if(start==21){media_cmd_poll(1);query_read();}
        if(start==23){if(!require_approval)return att_error(out,op,start,0x08);voice_endpoint_read();}

        memcpy(out + 1, db[start].value,
               db[start].length);

        if(start==17)media_cmd[1]=0; /* read-once; do not replay a toggle */
        if (start == 9)
            printf("FUEL READ: %u%% (simulated)\n", fuel);

        return db[start].length + 1;
    }

    /* Write navigation direction */

    if (op == 0x12 && n >= 3)
    {
        if (!start || start > LAST_HANDLE)
            return att_error(out, op, start, 0x01);

        if (!gate_open())return att_error(out,op,start,0x08);
        if (!db[start].writable)
            return att_error(out, op, start, 0x03);

        if(start==15){
            if(n!=23)return att_error(out,op,start,0x0D);
            if(p[4]==9){if(!doc_forward(p+3))return att_error(out,op,start,0x13);out[0]=0x13;return 1;}
            if(!cp_valid(p+3,20,0))return att_error(out,op,start,0x13);
            companion_count[p[4]]++;publish_to_guests(p+3,CP_PORT);out[0]=0x13;return 1;
        }
        if (start == 11) {
            if (n != 23) return att_error(out, op, start, 0x0D);
            if (!accept_nav(p+3)) return att_error(out, op, start, 0x13);
            out[0]=0x13;
            return 1;
        }

        if (n != 4)
            return att_error(out, op, start, 0x0D);

        if (p[3] > 3)
            return att_error(out, op, start, 0x13);

        direction = p[3];

        const char *names[] = {
            "STRAIGHT", "LEFT", "RIGHT", "U-TURN"
        };

        printf("NAVIGATION UPDATE: %s\n",
               names[direction]);

        out[0] = 0x13;
        return 1;
    }

    /* Unsupported commands must not receive errors. */

    if (op & 0x40)
        return 0;

    if (op == 0x1E)
        return 0;

    return att_error(out, op, 0, 0x06);
}

static void bt_state(const char *state)
{
    uint8_t p[20]={1,CP_LINK,0,0,1,0};
    p[5]=!strcmp(state,"CONNECTED")?approval_state:!strcmp(state,"READY")?1:0;
    if(p[5]==3){for(int i=0;i<4;i++)p[6+i]=(uint8_t)(approval_nonce>>(8*i));}
    publish_to_guests(p,CP_PORT);
    FILE *f=fopen("/tmp/visteon_ble.state.new","w");
    if(f){fprintf(f,"%s\n",state);if(fclose(f)==0)rename("/tmp/visteon_ble.state.new","/tmp/visteon_ble.state");}
}
static int monitor_connection(void)
{
    uint16_t handle = 0;
    int connected = 0;

    uint8_t pending[ATT_MTU];
    unsigned int pending_len = 0;

    uint8_t assembled[ATT_MTU + 4];
    unsigned int received = 0;
    unsigned int required = 0;

    uint64_t heartbeat = 0, next_diag = 0;
    bt_state("READY");

    printf("\nGATT SERVER READY\n");
    printf("Connect with nRF Connect.\n");

    while (1)
    {
        if(!uart_rx_pump())return 0;
        phone_poll();if(!uart_rx_pump())return 0;
        media_cmd_poll(connected);if(!uart_rx_pump())return 0;doc_poll();
        if(now_ms() >= heartbeat){bt_state(connected?"CONNECTED":"READY");heartbeat=now_ms()+2000;}
        if(now_ms()>=next_diag){next_diag=now_ms()+10000;printf("CP_TX link=%d road=%u title=%u artist=%u media=%u pos=%u route=%u\n",connected?approval_state:1,companion_count[3],companion_count[4],companion_count[5],companion_count[6],companion_count[7],companion_count[8]);printf("UART_RX_HIGH_WATER=%u MCR=0x%02X\n",rx_high_water,(unsigned)reg_read(UART_MCR));}
        uint8_t type;

        if (!read_byte(&type, now_ms() + 20)) {
            if (uart_fault) return 0;
            continue;
        }

        if (type == 0x00) {
            printf("Unexpected H4 zero during active monitor; reset required\n");
            return 0;
        }

        uint64_t timeout = now_ms() + 2000;

        if (type == 0x04)
        {
            uint8_t event, len, d[256];

            if (!read_byte(&event, timeout) ||
                !read_byte(&len, timeout))
                return 0;

            for (unsigned int i = 0; i < len; i++)
                if (!read_byte(&d[i], timeout))
                    return 0;

            if (event == 0x3E && len >= 19 &&
                d[0] == 0x01 && d[1] == 0)
            {
                handle = le16(d + 2) & 0x0FFF;
                connected = 1;
                approval_begin();
                bt_state("CONNECTED");
                acl_credits = acl_capacity;

                printf("PHONE CONNECTED: 0x%04X\n",
                       handle);
            }

            /* Controller returns ACL buffer credits */

            if (event == 0x13 && len == 5 &&
                d[0] == 1 &&
                (le16(d + 1) & 0x0FFF) == handle)
            {
                acl_credits += le16(d + 3);

                if (acl_credits > acl_capacity)
                    acl_credits = acl_capacity;

                if (pending_len && acl_credits)
                {
                    if (!send_att(handle,
                                  pending, pending_len))
                        return 0;

                    pending_len = 0;
                }
            }

            if (event == 0x05 && len >= 4 &&
                d[0] == 0 && connected)
            {
                bt_state("READY");
                printf("PHONE DISCONNECTED: 0x%02X\n",
                       d[3]);

                return 1;
            }

            continue;
        }

        if (type != 0x02)
        {
            printf("Unexpected H4 type: %02X\n", type);
            return 0;
        }

        uint8_t h[4];
        uint8_t data[1024];

        for (unsigned int i = 0; i < 4; i++)
            if (!read_byte(&h[i], timeout))
                return 0;

        unsigned int length = le16(h + 2);
        uint16_t flags = le16(h);

        for (unsigned int i = 0; i < length; i++)
        {
            uint8_t b;

            if (!read_byte(&b, timeout))
                return 0;

            if (i < sizeof(data))
                data[i] = b;
        }

        if (!connected ||
            (flags & 0x0FFF) != handle ||
            length > sizeof(data))
            continue;

        unsigned int pb = (flags >> 12) & 3;

        /* Reassemble small L2CAP packets */

        if (pb == 0 || pb == 2)
        {
            received = 0;
            required = 0;

            if (length < 4)
                continue;

            if (le16(data + 2) != 0x0004)
                continue;

            required = le16(data) + 4;

            if (required > sizeof(assembled))
            {
                required = 0;
                continue;
            }
        }
        else if (pb != 1 || !required)
        {
            continue;
        }

        if (length > required - received)
        {
            required = received = 0;
            continue;
        }

        memcpy(assembled + received, data, length);
        received += length;

        if (received != required)
            continue;

        uint8_t reply[ATT_MTU];

        unsigned int n = att_process(
            assembled + 4, required - 4, reply);

        required = received = 0;

        if (!n)
            continue;

        if (acl_credits)
        {
            if (!send_att(handle, reply, n))
                return 0;
        }
        else
        {
            if (pending_len)
            {
                printf("ACL transmit queue full\n");
                return 0;
            }

            memcpy(pending, reply, n);
            pending_len = n;
        }
    }

    return connected;
}

int main(int argc, char **argv)
{
    int result = EXIT_FAILURE;
    require_approval=(argc==2&&!strcmp(argv[1],"--require-approval"));
    if(argc>2||(argc==2&&!require_approval&&strcmp(argv[1],"--stop"))){fprintf(stderr,"Usage: %s [--require-approval|--stop]\n",argv[0]);return 1;}

    uint8_t random_address[6] = {
        0xEF, 0x25, 0x69, 0x93, 0x58, 0xFB
    };

    uint8_t adv_disable[] = {0x00};
    uint8_t adv_enable[]  = {0x01};

    uint8_t adv_params[15] = {
        0xA0, 0x00,  /* Min interval: 100 ms */
        0xA0, 0x00,  /* Max interval: 100 ms */
        0x00,        /* Connectable ADV_IND */
        0x01,        /* Random own address */
        0x00,        /* Peer address type */
        0, 0, 0, 0, 0, 0,
        0x07,        /* All three channels */
        0x00         /* Accept all */
    };

    uint8_t adv_data[32] = {
        16,          /* Advertising data length */
        0x02, 0x01, 0x06,
        0x0C, 0x09,
        'V','I','S','T','E','O','N',
        '-','Q','N','X'
    };

    setvbuf(stdout, NULL, _IOLBF, 0);

    printf("\n====================================\n");
    printf(" VISTEON QNX BLE V65.3 ADVERTISING\n");
    printf("====================================\n");

    void *mapping = mmap(
        NULL,
        UART_SIZE,
        PROT_READ | PROT_WRITE | PROT_NOCACHE,
        MAP_SHARED | MAP_PHYS,
        -1,
        (off_t)UART_BASE
    );

    if (mapping == MAP_FAILED)
    {
        perror("MMIO failed");
        return EXIT_FAILURE;
    }

    uart = (volatile uint32_t *)mapping;

    if (!uart_init())
        goto cleanup;

    if (!wait_register(UART_MSR, MSR_CTS, 3000))
    {
        printf("CTS inactive\n");
        goto cleanup;
    }

    if (argc == 2 && strcmp(argv[1], "--stop") == 0)
    {
        if (send_command(0x200A, adv_disable, 1,
                         "Disable advertising"))
            result = EXIT_SUCCESS;

        goto cleanup;
    }

    if (!send_command(0x0C03, NULL, 0,
                      "HCI Reset"))
        goto cleanup;


    uint8_t event_mask[8] = {
        0x10, 0, 0, 0, 0, 0, 0, 0x20
    };

    uint8_t le_event_mask[8] = {
        0x01, 0, 0, 0, 0, 0, 0, 0
    };

    if (!send_command(0x0C01, event_mask, 8,
                      "Set HCI event mask"))
        goto cleanup;

    if (!send_command(0x2001, le_event_mask, 8,
                      "Set LE event mask"))
        goto cleanup;

    if (!init_acl_buffers())
        goto cleanup;

    if (!send_command(0x2005, random_address, 6,
                      "Set random address"))
        goto cleanup;

    if (!send_command(0x2006, adv_params, 15,
                      "Advertising parameters"))
        goto cleanup;

    if (!send_command(0x2008, adv_data, 32,
                      "Advertising data"))
        goto cleanup;

    if (!send_command(0x200A, adv_enable, 1,
                      "Enable advertising"))
        goto cleanup;

    printf("\n====================================\n");
    printf(" BLE ADVERTISING: ACTIVE\n");
    printf("====================================\n");
    printf("Device name : VISTEON-QNX\n");
    printf("Interval    : 100 ms\n");
    printf("Mode        : Connectable\n");

    printf("BLE Address : ");

    for (int i = 5; i >= 0; i--)
        printf("%02X%s", random_address[i],
               i == 0 ? "\n" : ":");

    if (!gateway_open()) {
        printf("NAV gateway unavailable; GATT bench test only: %s\n",strerror(errno));
    }
    if(phone_open()) printf("PHONE_TELEMETRY_READY UDP %u\n",PHONE_TELEMETRY_PORT);
    else perror("PHONE_TELEMETRY_BIND");
    if(doc_open_socket())puts("DOCUMENT_RELAY_READY UDP 5114");else perror("DOCUMENT_RELAY_BIND");
    if(media_cmd_open())puts("MEDIA_COMMAND_READY UDP 5111");else perror("MEDIA_COMMAND_BIND");
    result = monitor_connection() ? EXIT_SUCCESS : EXIT_FAILURE;

cleanup:
    bt_state("OFFLINE");
    if (nav_socket >= 0) close(nav_socket);
    if(media_cmd_fd>=0)close(media_cmd_fd);
    if(doc_fd>=0)close(doc_fd);
    if(phone_fd>=0) close(phone_fd);
    munmap(mapping, UART_SIZE);
    return result;
}
