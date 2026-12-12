#ifndef VISTEON_STATUS_H
#define VISTEON_STATUS_H
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
/* Read two short volatile status files at most once per second. No network I/O. */
static int vs_wifi_state,vs_ble_state;
static int vs_read_state(const char *path,const char *ready,const char *linked){
    struct stat st; time_t t=time(NULL); char b[32];
    if(stat(path,&st)||t==(time_t)-1||difftime(t,st.st_mtime)>18||difftime(t,st.st_mtime)<-18)return 0;
    FILE *f=fopen(path,"r"); if(!f)return 0;
    int ok=fgets(b,sizeof b,f)!=NULL; fclose(f);if(!ok)return 0;
    b[strcspn(b,"\r\n")]=0; if(!strcmp(b,linked))return 2;if(!strcmp(b,ready))return 1;return 0;
}
/* In a VM there is no guest Wi-Fi radio. Report virtual network route
 * availability, not physical Wi-Fi or verified Internet connectivity. */
static int vs_online_allowed;
static int vs_default_route(void){
    FILE *f=fopen("/proc/net/route","r");
    if(!f)return 0;
    char line[512],iface[64]; unsigned long dest,flags; int found=0;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"%63s %lx %*x %lx",iface,&dest,&flags)==3 &&
           dest==0 && (flags&1) && strcmp(iface,"lo")){found=1;break;}
    }
    fclose(f);return found;
}
static void vs_poll(void){static time_t last=-1;struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)||t.tv_sec==last)return;
    last=t.tv_sec;vs_wifi_state=vs_online_allowed&&vs_default_route()?2:0;
    vs_ble_state=0; /* No guest Bluetooth device/forwarder configured. */
}
static int vs_wifi(void){return vs_wifi_state==2;}
static const char *vs_wifi_label(void){return vs_wifi()?"NET ROUTE READY":"NET OFFLINE";}
static const char *vs_ble_label(void){return vs_ble_state==2?"BLE CONNECTED":vs_ble_state==1?"BLE READY":"BLE OFFLINE";}
#endif
