/* Linux headless EGL backend for the original HORIZON UI.
 * Compile this translation unit only; it includes the original implementation.
 * No QNX Screen, physical display or GPU is required. */
#define HOST_PREVIEW 1
#include "main.c"
#include <limits.h>

static volatile sig_atomic_t running=1;
static void on_signal(int sig){(void)sig;running=0;}
static double monotime(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (double)t.tv_sec+t.tv_nsec*1e-9;}
#include "live_stream.h"
#include "hdmi_input.h"
static void sleep_until(double t){
    struct timespec ts={(time_t)t,(long)((t-floor(t))*1e9)};
    int rc;do{rc=clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&ts,NULL);}while(rc==EINTR&&running);
}
static int number(const char *s,int min,int max,int *out){char *end;errno=0;long v=strtol(s,&end,10);if(errno||end==s||*end||v<min||v>max)return 0;*out=(int)v;return 1;}
static int page_index(const char *s){if(!strcmp(s,"map"))return NAV;const char *names[]={"home","nav","music","video","camera","cheyon","settings"};for(int i=0;i<PAGE_COUNT;i++)if(!strcmp(s,names[i]))return i;return -1;}
static int cmp_double(const void *a,const void *b){double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
static int snapshot(const char *name,int w,int h){
    size_t bytes=(size_t)w*h*4; unsigned char *rgba=malloc(bytes),*row=malloc((size_t)w*3);
    if(!rgba||!row){free(rgba);free(row);return 0;}
    glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    if(glGetError()!=GL_NO_ERROR){free(rgba);free(row);return 0;}
    FILE *f=fopen(name,"wb");int ok=f!=NULL;
    if(f){if(fprintf(f,"P6\n%d %d\n255\n",w,h)<0)ok=0;
        for(int y=h-1;y>=0&&ok;y--){for(int x=0;x<w;x++)memcpy(row+3*x,rgba+((size_t)y*w+x)*4,3);if(fwrite(row,3,w,f)!=(size_t)w)ok=0;}if(fclose(f))ok=0;}
    free(rgba);free(row);return ok;
}
#define EGL_CHECK(x) do{if(!(x)){fprintf(stderr,"%s failed: EGL 0x%x\n",#x,(unsigned)eglGetError());goto cleanup;}}while(0)
int main(int argc,char **argv){
    int frames=300,fps=30,warmup=30,page=HOME,w=960,h=540,result=EXIT_FAILURE,current=0,completed=0,overruns=0;
    struct hs_stream stream={0}; int stream_port=0,quality=90,input_port=0;
    struct hi_input input={.listenfd=-1,.fd=-1};
    int forever=0; int start_video=0; const char *shot=NULL; double *samples=NULL,begin=0,last_start=0,sum=0;
    EGLDisplay ed=EGL_NO_DISPLAY;EGLContext ec=EGL_NO_CONTEXT;EGLSurface es=EGL_NO_SURFACE;EGLConfig cfg;EGLint count=0;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--frames")&&i+1<argc&&number(argv[++i],1,100000,&frames)){}
        else if(!strcmp(argv[i],"--fps")&&i+1<argc&&number(argv[++i],1,60,&fps)){}
        else if(!strcmp(argv[i],"--warmup")&&i+1<argc&&number(argv[++i],0,1000,&warmup)){}
        else if(!strcmp(argv[i],"--page")&&i+1<argc&&(page=page_index(argv[++i]))>=0){}
        else if(!strcmp(argv[i],"--snapshot")&&i+1<argc)shot=argv[++i];
        else if(!strcmp(argv[i],"--stream")&&i+1<argc&&number(argv[++i],1024,65535,&stream_port)){}
        else if(!strcmp(argv[i],"--jpeg-quality")&&i+1<argc&&number(argv[++i],30,95,&quality)){}
        else if(!strcmp(argv[i],"--input")&&i+1<argc&&number(argv[++i],1024,65535,&input_port)){}
        else if(!strcmp(argv[i],"--resolution")&&i+1<argc){
            const char *res=argv[++i];
            if(!strcmp(res,"800x480")){w=800;h=480;}
            else if(!strcmp(res,"960x540")){w=960;h=540;}
            else if(!strcmp(res,"1024x576")){w=1024;h=576;}
            else if(!strcmp(res,"1280x720")){w=1280;h=720;}
            else if(!strcmp(res,"1920x1080")){w=1920;h=1080;}
            else {fprintf(stderr,"Unsupported resolution: %s\n",res);return EXIT_FAILURE;}
        }
        else if(!strcmp(argv[i],"--jpeg-444"))hs_full_chroma=1;
        else if(!strcmp(argv[i],"--forever"))forever=1;
        else if(!strcmp(argv[i],"--online"))vs_online_allowed=1;
        else if(!strcmp(argv[i],"--bench-video"))bench_video=1;
        else if(!strcmp(argv[i],"--video")&&i+1<argc)video_path=argv[++i];
        else if(!strcmp(argv[i],"--play-local-video"))start_video=1;
        else {fprintf(stderr,"Usage: %s [--forever] [--frames N] [--fps 1..60] [--warmup N] [--page home|nav|music|video|camera|settings|cheyon] [--snapshot FILE.ppm] [--online] [--stream PORT] [--input PORT] [--jpeg-quality 30..95] [--jpeg-444] [--resolution 800x480|960x540|1024x576|1280x720|1920x1080] [--bench-video --video FILE --play-local-video]\n",argv[0]);return EXIT_FAILURE;}
    }
    if(start_video&&(!bench_video||page!=VIDEO)){fprintf(stderr,"Local video test requires --page video --bench-video\n");return EXIT_FAILURE;}
    signal(SIGINT,on_signal);signal(SIGTERM,on_signal);
    if(setenv("EGL_PLATFORM","surfaceless",1)||setenv("LIBGL_ALWAYS_SOFTWARE","1",1)||setenv("LP_NUM_THREADS","2",0)){perror("setenv");return EXIT_FAILURE;}
    /* Ensure cache location is absolute; only this project's directories are used. */
    char cwd[PATH_MAX],cache[PATH_MAX],assets[PATH_MAX];if(!getcwd(cwd,sizeof cwd)){perror("getcwd");return EXIT_FAILURE;}
    if(snprintf(cache,sizeof cache,"%s/map_cache",cwd)>=(int)sizeof cache){fprintf(stderr,"Path too long\n");return EXIT_FAILURE;}
    if(mkdir(cache,0700)&&errno!=EEXIST){perror("mkdir map_cache");return EXIT_FAILURE;}
    if(setenv("HORIZON_MAP_CACHE_DIR",cache,0)||setenv("HORIZON_MAP_CA","/etc/ssl/certs/ca-certificates.crt",0)){perror("setenv");return EXIT_FAILURE;}
    if(snprintf(assets,sizeof assets,"%s/assets",cwd)>=(int)sizeof assets || setenv("HORIZON_UI_ASSETS",assets,0)){fprintf(stderr,"Invalid asset path\n");return EXIT_FAILURE;}
    if(forever)warmup=0; /* Show first frame as soon as receiver connects. */
    if(!forever){samples=calloc((size_t)frames,sizeof *samples);if(!samples)return EXIT_FAILURE;}
    const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    const EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};const EGLint pa[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE};
    ed=eglGetDisplay(EGL_DEFAULT_DISPLAY);EGL_CHECK(ed!=EGL_NO_DISPLAY);EGL_CHECK(eglInitialize(ed,NULL,NULL));
    EGL_CHECK(eglBindAPI(EGL_OPENGL_ES_API));EGL_CHECK(eglChooseConfig(ed,attrs,&cfg,1,&count)&&count>0);
    ec=eglCreateContext(ed,cfg,EGL_NO_CONTEXT,ca);EGL_CHECK(ec!=EGL_NO_CONTEXT);
    es=eglCreatePbufferSurface(ed,cfg,pa);EGL_CHECK(es!=EGL_NO_SURFACE);
    EGL_CHECK(eglMakeCurrent(ed,es,es,ec));current=1;
    if(init_gl()!=0){fprintf(stderr,"GL initialization failed\n");goto cleanup;}
    map_reset();choose_page(page);
    if(start_video){video_selected=1;if(!video_open()){fprintf(stderr,"Could not open local video\n");goto cleanup;}ui.video=1;}
    printf("CHEYON V2 Debian HD | %dx%d | target=%d FPS | page=%s\n",w,h,fps,pages[page]);
    printf("GL_RENDERER: %s\n",(const char*)glGetString(GL_RENDERER));fflush(stdout);
    if(stream_port&&!hs_start(&stream,stream_port,w,h,quality)){fprintf(stderr,"Stream startup failed (port in use or allocation error)\n");goto cleanup;}
    if(input_port&&!hi_start(&input,input_port)){fprintf(stderr,"Input startup failed\n");goto cleanup;}
    if(forever&&!cc_start())fprintf(stderr,"CAMERA_RECEIVER_THREAD_FAILED\n");
    const double period=1.0/fps;double next=monotime(),prev=next;
    for(int i=0;running&&(forever||i<warmup+frames);i+=(i<warmup+frames)){
        sleep_until(next);if(!running)break;
        double start=monotime();if(i==warmup)begin=start;
        hi_poll(&input);step_ui(start-prev);prev=start;draw_ui(w,h);
        /* pbuffer has no physical vsync: complete drawing before measuring. */
        glFinish();
        if(i>=warmup&&stream.started){
            int slot;unsigned char *dest=hs_reserve(&stream,&slot);
            if(dest){double cap=monotime();glPixelStorei(GL_PACK_ALIGNMENT,1);
                glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,dest);
                hs_publish(&stream,slot,glGetError()==GL_NO_ERROR,monotime()-cap);
            }
        }
        double end=monotime();
        if(!forever&&i>=warmup){double elapsed=end-start;samples[completed++]=elapsed;sum+=elapsed;last_start=start;if(elapsed>period)overruns++;}
        next+=period;
        /* No catch-up bursts after a slow frame. */
        if(next<end)next=end;
    }
    if(shot&&(completed||forever)&&!snapshot(shot,w,h)){fprintf(stderr,"Snapshot failed: %s\n",shot);goto cleanup;}
    if(completed){qsort(samples,(size_t)completed,sizeof *samples,cmp_double);double span=last_start-begin;
        printf("MEASURED_FRAMES=%d\nRENDER_AVG_MS=%.3f\nRENDER_P95_MS=%.3f\nRENDER_P99_MS=%.3f\nRENDER_MAX_MS=%.3f\nFRAME_BUDGET_MS=%.3f\nOVER_BUDGET=%d\nACHIEVED_FPS=%.2f\n",completed,sum/completed*1000,samples[(int)ceil(completed*.95)-1]*1000,samples[(int)ceil(completed*.99)-1]*1000,samples[completed-1]*1000,period*1000,overruns,completed>1&&span>0?(completed-1)/span:0.0);
        if(shot)printf("SNAPSHOT=%s\n",shot);
        fflush(stdout);result=EXIT_SUCCESS;}
    if(forever)result=EXIT_SUCCESS;
cleanup:
    vn_close();cp_close();
    cc_shutdown();
    hi_stop(&input);
    hs_stop(&stream);
    if(current){cleanup_gl();eglMakeCurrent(ed,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);}
    if(ed!=EGL_NO_DISPLAY){if(es!=EGL_NO_SURFACE)eglDestroySurface(ed,es);if(ec!=EGL_NO_CONTEXT)eglDestroyContext(ed,ec);eglTerminate(ed);}
    free(samples);return result;
}
