/* POSIX/QNX voice meter: 16 kHz signed 16-bit little-endian mono PCM.
 * Does not capture audio or implement an AI model. Feed existing mic/TTS PCM. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#define N 640
static double now(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return t.tv_sec+t.tv_nsec/1e9;}
static void analyze(const int16_t *v,double *rms,double *hz){
    double x[N/2],mean=0,sq=0,c[116]={0};
    for(int i=0;i<N/2;i++){x[i]=(v[2*i]+(double)v[2*i+1])/65536.;mean+=x[i];}mean/=N/2;
    for(int i=0;i<N/2;i++){x[i]-=mean;sq+=x[i]*x[i];}*rms=sqrt(sq/(N/2));*hz=0;
    if(*rms<.008)return;
    double best=0;int lag=0;
    for(int l=17;l<=115;l++){double ab=0,aa=0,bb=0;for(int i=0;i<N/2-l;i++){double a=x[i],b=x[i+l];ab+=a*b;aa+=a*a;bb+=b*b;}c[l]=ab/sqrt(aa*bb+1e-12);if(c[l]>best){best=c[l];lag=l;}}
    if(best<.65)return;
    for(int l=18;l<115;l++)if(c[l]>=c[l-1]&&c[l]>=c[l+1]&&c[l]>.88*best&&c[l]>.65){lag=l;break;}
    *hz=8000./lag;
}
static int publish(double rms,double hz,const char *mode){
    char path[]="/tmp/cheyon_voice.XXXXXX";int fd=mkstemp(path);if(fd<0){perror("mkstemp");return 0;}
    FILE *f=fdopen(fd,"w");if(!f){close(fd);unlink(path);return 0;}
    int ok=fprintf(f,"CHEYON1 %.6f %.5f %.2f %s\n",now(),rms,hz,mode)>0;
    if(fchmod(fd,0644))ok=0;
    if(fclose(f))ok=0;
    if(!ok||rename(path,"/tmp/cheyon_voice.state")){unlink(path);return 0;}return 1;
}
int main(int argc,char **argv){
    if(argc!=2 || (strcmp(argv[1],"--demo")&&strcmp(argv[1],"--test")&&strcmp(argv[1],"listening")&&strcmp(argv[1],"speaking"))){fprintf(stderr,"Usage: %s --demo | --test | listening | speaking\nPCM modes read 16 kHz s16le mono on stdin.\n",argv[0]);return 2;}
    int demo=!strcmp(argv[1],"--demo"),test=!strcmp(argv[1],"--test");int16_t samples[N];double phase=0,start=now(),last=-1;
    for(;;){double t=now()-start;
        if(demo||test){double hz=test?200.:180+75*sin(t*1.8),amp=test?.25:.14+.10*sin(t*4);for(int i=0;i<N;i++){phase+=6.283185307179586*hz/16000.;samples[i]=(int16_t)(32767*amp*sin(phase));}}
        else{unsigned char raw[N*2];size_t n=fread(raw,1,sizeof(raw),stdin);if(n!=sizeof(raw))break;for(int i=0;i<N;i++)samples[i]=(int16_t)((uint16_t)raw[2*i]|((uint16_t)raw[2*i+1]<<8));}
        double rms,hz;analyze(samples,&rms,&hz);
        if(test){printf("200 Hz test: estimated %.2f Hz, RMS %.4f\n",hz,rms);return fabs(hz-200)<5?0:1;}
        if(now()-last>=.08){if(!publish(rms,hz,demo?"demo":argv[1]))return 1;last=now();}
        if(demo){struct timespec delay={0,40000000};nanosleep(&delay,NULL);}
    }return ferror(stdin)?1:0;
}
