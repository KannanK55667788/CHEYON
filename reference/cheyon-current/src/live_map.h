/* HORIZON V4.3: responsive raster-map prototype. Included after UI helpers.
 * All network, disk and PNG work is performed by one worker; only UI owns GL.
 * OSM standard tiles: interactive viewport only, no offline downloads/prefetch.
 */
#include <pthread.h>
#include <strings.h>
#include <utime.h>
#include <curl/curl.h>
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 256
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define MAP_X 84.f
#define MAP_Y 44.f
#define MAP_W 928.f
#define MAP_H 548.f
#define MAP_SIZE 256.0
#define MAP_GPU 128
#define MAP_DISK 512
#define MAP_MAX_PNG (512u*1024u)
#define MAP_MAGIC 0x484d3301u
#define MAP_CA "/etc/ssl/certs/ca-certificates.crt"
typedef struct { int z,x,y; } TileKey;
typedef struct { unsigned magic; TileKey key; unsigned len; int64_t expiry, ttl; char etag[160], modified[96]; } MapMeta;
typedef struct { unsigned char *data; size_t len; int64_t ttl,age,expires,date; int no_store,no_cache; char etag[160],modified[96]; } MapHttp;
typedef struct { TileKey key; unsigned char *rgba; int status; int64_t expiry; } MapResult;
typedef struct { TileKey key; GLuint tex; unsigned long seen, generation; int64_t expiry; } MapGpu;
static pthread_mutex_t map_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t map_cond=PTHREAD_COND_INITIALIZER;
static pthread_t map_thread;
static int map_started,map_attempted,map_stop,map_busy,map_pending,map_ready;
/* V471_MAP_OFFLINE: worker reads this flag only under map_lock. */
static int map_network_available;
static int map_cancel_transfer(void *opaque,curl_off_t total,curl_off_t received,curl_off_t utotal,curl_off_t sent){
    (void)opaque;(void)total;(void)received;(void)utotal;(void)sent;
    pthread_mutex_lock(&map_lock);
    int cancel=!map_network_available||map_stop;
    pthread_mutex_unlock(&map_lock);
    return cancel;
}
static TileKey map_request;
static MapResult map_result;
static MapGpu map_gpu[MAP_GPU];
static unsigned long map_frame, map_generation;
typedef struct { int valid,z; double cx,cy; } MapView;
static MapView map_shown, map_target;
static int map_loading, map_needed, map_loaded;
static int map_view_has(MapView v,TileKey k){
    if(!v.valid||v.z!=k.z)return 0;
    int n=1<<v.z;double cx=v.cx*n,cy=v.cy*n;
    double l=cx-MAP_W/(2*MAP_SIZE),t=cy-MAP_H/(2*MAP_SIZE);
    if(k.y<(int)floor(t)||k.y>=(int)ceil(t+MAP_H/MAP_SIZE))return 0;
    for(int x=(int)floor(l);x<(int)ceil(l+MAP_W/MAP_SIZE);x++)
        if(((x%n)+n)%n==k.x)return 1;
    return 0;
}
static int map_zoom=14,map_drag=0,map_status=0,map_count=0;
static double map_cx,map_cy,map_delay,map_retry;
static float map_last_x,map_last_y;
static char map_agent[256]="HORIZON-VisteonScholar-Debian/3.0";
static const char *map_ca=MAP_CA;
static const char *map_cache_dir="map_cache";
static size_t map_cache_limit=12u*1024u*1024u;
static const char *map_base="https://tile.openstreetmap.org";
static unsigned map_provider_id=0;
static int map_equal(TileKey a,TileKey b){return a.z==b.z&&a.x==b.x&&a.y==b.y;}
static void map_reset(void){
    /* Default VIEW only, not GPS: Gandhipuram, Coimbatore. */
    double lat=11.0168*PI/180.;map_zoom=14;
    map_cx=(76.9558+180.)/360.;map_cy=(1.-asinh(tan(lat))/PI)/2.;map_delay=.10;
}
static void map_clamp(void){map_cx-=floor(map_cx);map_cy=clamp(map_cy,0.,1.);}
static void map_pan(float x,float y){
    double span=MAP_SIZE*(1<<map_zoom);
    map_cx-=(x-map_last_x)/span;map_cy-=(y-map_last_y)/span;
    map_last_x=x;map_last_y=y;map_clamp();map_delay=.10;
}
static size_t map_write(char *ptr,size_t size,size_t n,void *arg){
    MapHttp *h=arg;if(size&&n>MAP_MAX_PNG/size)return 0;size_t bytes=size*n;
    if(bytes>MAP_MAX_PNG-h->len)return 0;
    memcpy(h->data+h->len,ptr,bytes);h->len+=bytes;return bytes;
}
static void map_value(char *out,size_t cap,const char *p){
    while(*p==' '||*p=='\t')p++;
    size_t n=strcspn(p,"\r\n");
    if(n>=cap)n=cap-1;
    memcpy(out,p,n);out[n]=0;
}
static size_t map_header(char *ptr,size_t size,size_t n,void *arg){
    MapHttp *h=arg;size_t bytes=size*n;char b[2048],v[256];if(bytes>=sizeof(b))return bytes;
    memcpy(b,ptr,bytes);b[bytes]=0;
    if(!strncasecmp(b,"HTTP/",5)){h->ttl=-1;h->age=0;h->expires=-1;h->date=-1;h->no_store=h->no_cache=0;h->etag[0]=h->modified[0]=0;}
    else if(!strncasecmp(b,"Cache-Control:",14)){
        char *p=b+14;for(;*p;p++)if(*p>='A'&&*p<='Z')*p+=(char)('a'-'A');
        char *s=strstr(b+14,"max-age=");if(s)h->ttl=strtoll(s+8,NULL,10);
        if(strstr(b+14,"no-store"))h->no_store=1;
        if(strstr(b+14,"no-cache"))h->no_cache=1;
    }else if(!strncasecmp(b,"Age:",4))h->age=strtoll(b+4,NULL,10);
    else if(!strncasecmp(b,"Expires:",8)){map_value(v,sizeof(v),b+8);h->expires=curl_getdate(v,NULL);}
    else if(!strncasecmp(b,"Date:",5)){map_value(v,sizeof(v),b+5);h->date=curl_getdate(v,NULL);}
    else if(!strncasecmp(b,"ETag:",5))map_value(h->etag,sizeof(h->etag),b+5);
    else if(!strncasecmp(b,"Last-Modified:",14))map_value(h->modified,sizeof(h->modified),b+14);
    return bytes;
}
static void map_file(char *path,size_t cap,int i){
    snprintf(path,cap,"%s/horizon_osm_v3_%08x_%03d.cache",map_cache_dir,map_provider_id,i);
}
/* Index the existing V3/V4 cache once on the worker thread. */
typedef struct { int valid; MapMeta meta; uint64_t used; } MapDiskEntry;
static MapDiskEntry map_disk[MAP_DISK];
static size_t map_disk_bytes;
static uint64_t map_disk_clock;
static int map_disk_indexed;
static size_t map_disk_size(int i){return sizeof(MapMeta)+map_disk[i].meta.len;}
static void map_disk_forget(int i){
    if(map_disk[i].valid)map_disk_bytes-=map_disk_size(i);
    map_disk[i].valid=0;
}
static void map_disk_note(int i,const MapMeta *m,uint64_t used){
    map_disk_forget(i);map_disk[i]=(MapDiskEntry){1,*m,used};
    map_disk_bytes+=map_disk_size(i);
    if(used>map_disk_clock)map_disk_clock=used;
}
static void map_disk_scan(void){
    if(map_disk_indexed)return;
    map_disk_indexed=1;
    for(int i=0;i<MAP_DISK;i++){
        char path[512];MapMeta m;struct stat st;map_file(path,sizeof(path),i);
        FILE *f=fopen(path,"rb");if(!f)continue;
        if(fread(&m,sizeof(m),1,f)==1&&m.magic==MAP_MAGIC&&m.len&&m.len<=MAP_MAX_PNG&&
           fstat(fileno(f),&st)==0&&st.st_size==(off_t)(sizeof(m)+m.len))
            map_disk_note(i,&m,st.st_mtime>0?(uint64_t)st.st_mtime:0);
        fclose(f);
    }
    fprintf(stderr,"Map cache indexed: %lu bytes / %lu bytes budget\n",(unsigned long)map_disk_bytes,(unsigned long)map_cache_limit);
}
static int map_disk_victim(int exclude){
    int victim=-1;int64_t now=(int64_t)time(NULL);
    for(int i=0;i<MAP_DISK;i++){
        if(i==exclude||!map_disk[i].valid)continue;
        if(victim<0){victim=i;continue;}
        int expired=map_disk[i].meta.expiry<=now,old_expired=map_disk[victim].meta.expiry<=now;
        if(expired>old_expired||(expired==old_expired&&map_disk[i].used<map_disk[victim].used))victim=i;
    }
    return victim;
}
static int map_disk_remove(int i){
    char path[512];map_file(path,sizeof(path),i);
    if(unlink(path)!=0&&errno!=ENOENT)return 0;
    map_disk_forget(i);return 1;
}
static int map_cache_find(TileKey k,MapMeta *m,unsigned char *data,int *found){
    map_disk_scan();*found=0;
    for(int i=0;i<MAP_DISK;i++){
        if(!map_disk[i].valid||!map_equal(map_disk[i].meta.key,k))continue;
        char path[512];MapMeta a;map_file(path,sizeof(path),i);
        FILE *f=fopen(path,"rb");
        if(f){
            int ok=fread(&a,sizeof(a),1,f)==1&&a.magic==MAP_MAGIC&&map_equal(a.key,k)&&a.len&&a.len<=MAP_MAX_PNG&&fread(data,1,a.len,f)==a.len;
            fclose(f);
            if(ok){a.etag[sizeof(a.etag)-1]=0;a.modified[sizeof(a.modified)-1]=0;*m=a;*found=1;map_disk_note(i,&a,++map_disk_clock);(void)utime(path,NULL);return i;}
        }
        map_disk_forget(i);return i;
    }
    for(int i=0;i<MAP_DISK;i++)if(!map_disk[i].valid)return i;
    return map_disk_victim(-1);
}
static int map_cache_save(int slot,const MapMeta *m,const unsigned char *data){
    if(slot<0||slot>=MAP_DISK)return 0;
    map_disk_scan();
    size_t incoming=sizeof(*m)+m->len;
    if(incoming>map_cache_limit)return 0;
    while(map_disk_bytes+incoming-(map_disk[slot].valid?map_disk_size(slot):0)>map_cache_limit){
        int victim=map_disk_victim(slot);
        if(victim<0||!map_disk_remove(victim))return 0;
    }
    char path[512],tmp[560];map_file(path,sizeof(path),slot);
    snprintf(tmp,sizeof(tmp),"%s.tmp.%ld",path,(long)getpid());
    FILE *f=fopen(tmp,"wb");
    if(!f){int e=errno;fprintf(stderr,"Map cache fopen %s: %s (%d)\n",tmp,strerror(e),e);return 0;}
    int ok=fwrite(m,sizeof(*m),1,f)==1&&fwrite(data,1,m->len,f)==m->len;
    if(!ok){int e=errno;fprintf(stderr,"Map cache fwrite %s: %s (%d)\n",tmp,strerror(e),e);}
    if(fclose(f)!=0){int e=errno;fprintf(stderr,"Map cache fclose %s: %s (%d)\n",tmp,strerror(e),e);ok=0;}
    if(ok&&rename(tmp,path)!=0){int e=errno;fprintf(stderr,"Map cache rename %s -> %s: %s (%d)\n",tmp,path,strerror(e),e);ok=0;}
    if(!ok)unlink(tmp);
    else map_disk_note(slot,m,++map_disk_clock);
    return ok;
}
static unsigned char *map_decode(const unsigned char *buf,unsigned len){
    int w=0,h=0,c=0;if(!stbi_info_from_memory(buf,(int)len,&w,&h,&c)||w!=256||h!=256)return NULL;
    unsigned char *p=stbi_load_from_memory(buf,(int)len,&w,&h,&c,4);if(p&&(w!=256||h!=256)){stbi_image_free(p);return NULL;}return p;
}
/* status: 1 downloaded, 2 cache hit, -1 network/decode, -2 cache full,
 * -3 access denied/rate limited, -4 cache write error. */
static MapResult map_fetch(CURL *curl,TileKey k){
    MapResult result={.key=k,.status=-1};MapMeta m={0};int found=0;
    unsigned char *saved=malloc(MAP_MAX_PNG),*incoming=malloc(MAP_MAX_PNG);
    if(!saved||!incoming||!curl)goto done;
    int slot=map_cache_find(k,&m,saved,&found);int64_t now=(int64_t)time(NULL);
    if(found&&now<m.expiry){result.rgba=map_decode(saved,m.len);if(result.rgba){result.status=2;result.expiry=m.expiry;goto done;}found=0;}

    MapHttp h={.data=incoming,.ttl=-1,.expires=-1,.date=-1};char url[512],cond[224],err[CURL_ERROR_SIZE]={0};
    snprintf(url,sizeof(url),"%s/%d/%d/%d.png",map_base,k.z,k.x,k.y);
    struct curl_slist *headers=NULL;
    if(found&&m.etag[0]){snprintf(cond,sizeof(cond),"If-None-Match: %s",m.etag);headers=curl_slist_append(headers,cond);}
    else if(found&&m.modified[0]){snprintf(cond,sizeof(cond),"If-Modified-Since: %s",m.modified);headers=curl_slist_append(headers,cond);}
    curl_easy_reset(curl);
    curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_USERAGENT,map_agent);
    curl_easy_setopt(curl,CURLOPT_CAINFO,map_ca);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(curl,CURLOPT_IPRESOLVE,(long)CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,8L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,15L);
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,map_cancel_transfer);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,map_write);curl_easy_setopt(curl,CURLOPT_WRITEDATA,&h);
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,map_header);curl_easy_setopt(curl,CURLOPT_HEADERDATA,&h);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);curl_easy_setopt(curl,CURLOPT_ERRORBUFFER,err);
    CURLcode rc=curl_easy_perform(curl);long code=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);curl_slist_free_all(headers);
    if(rc==CURLE_ABORTED_BY_CALLBACK){result.status=-5;goto done;}
    if(rc!=CURLE_OK){fprintf(stderr,"Map %d/%d/%d: %s\n",k.z,k.x,k.y,err[0]?err:curl_easy_strerror(rc));goto done;}
    if(code==403||code==429){result.status=-3;fprintf(stderr,"Map HTTP %ld: stop requests and check provider policy\n",code);goto done;}
    if(code==200){result.rgba=map_decode(incoming,(unsigned)h.len);if(!result.rgba){fprintf(stderr,"Map: invalid PNG\n");goto done;}memset(&m,0,sizeof(m));m.len=(unsigned)h.len;memcpy(saved,incoming,h.len);}
    else if(code==304&&found){result.rgba=map_decode(saved,m.len);if(!result.rgba)goto done;}
    else{fprintf(stderr,"Map HTTP %ld\n",code);goto done;}
    now=(int64_t)time(NULL);int64_t age=h.age>0?h.age:0;if(h.date>=0&&now-h.date>age)age=now-h.date;
    int64_t ttl=h.ttl>=0?h.ttl:h.expires>=0?(h.expires-(h.date>=0?h.date:now)):code==304&&m.ttl>0?m.ttl:604800;
    if(ttl<0)ttl=0;
    if(h.no_cache)ttl=0;
    m.ttl=ttl;m.expiry=now+(ttl>age?ttl-age:0);m.magic=MAP_MAGIC;m.key=k;
    if(h.etag[0])snprintf(m.etag,sizeof(m.etag),"%s",h.etag);
    if(h.modified[0])snprintf(m.modified,sizeof(m.modified),"%s",h.modified);
    if(h.no_store){m.expiry=now;if(found&&slot>=0)(void)map_disk_remove(slot);}
    else if(!map_cache_save(slot,&m,saved)){result.status=-4;result.expiry=m.expiry;fprintf(stderr,"Map: cache write failed\n");goto done;}
    result.expiry=m.expiry;result.status=code==304?2:1;fprintf(stdout,"Map %d/%d/%d HTTP %ld (%u bytes)\n",k.z,k.x,k.y,code,m.len);fflush(stdout);
done:free(saved);free(incoming);return result;
}
static void *map_worker(void *unused){
    (void)unused;CURL *curl=curl_easy_init();
    for(;;){pthread_mutex_lock(&map_lock);while(!map_pending&&!map_stop)pthread_cond_wait(&map_cond,&map_lock);
        if(map_stop){pthread_mutex_unlock(&map_lock);break;}
        TileKey k=map_request;map_pending=0;pthread_mutex_unlock(&map_lock);
        MapResult r=map_fetch(curl,k);
        pthread_mutex_lock(&map_lock);map_result=r;map_ready=1;pthread_mutex_unlock(&map_lock);
    }if(curl)curl_easy_cleanup(curl);return NULL;
}
static void map_start(void){
    map_attempted=1;map_reset();const char *p=getenv("HORIZON_MAP_AGENT");if(p&&*p)snprintf(map_agent,sizeof(map_agent),"%s",p);
    p=getenv("HORIZON_MAP_CA");if(p&&*p)map_ca=p;
    p=getenv("HORIZON_MAP_CACHE_DIR");
    if(p&&*p){
        if(p[0]!='/'||strlen(p)>400){fprintf(stderr,"Map: invalid absolute cache directory\n");map_status=-4;return;}
        map_cache_dir=p;
    }
    p=getenv("HORIZON_MAP_CACHE_MB");
    if(p&&*p){char *end;unsigned long mb=strtoul(p,&end,10);
        if(!*end&&mb>=1&&mb<=256)map_cache_limit=(size_t)mb*1024u*1024u;
        else fprintf(stderr,"Map: invalid cache budget; using 12 MB\n");}
    fprintf(stderr,"Map cache directory: %s (%lu MiB budget)\n",map_cache_dir,(unsigned long)(map_cache_limit/(1024u*1024u)));
    /* Optional provider change: only use an HTTPS base serving the same z/x/y.png layout and attribution. */
    p=getenv("HORIZON_OSM_BASE");if(p&&!strncmp(p,"https://",8)&&strlen(p)<300)map_base=p;
    for(const unsigned char *q=(const unsigned char*)map_base;*q;q++)map_provider_id=map_provider_id*33u+*q;
    if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK){map_status=-1;return;}
    if(pthread_create(&map_thread,NULL,map_worker,NULL)!=0){curl_global_cleanup();map_status=-1;return;}map_started=1;
}
static int map_lookup(TileKey k){for(int i=0;i<MAP_GPU;i++)if(map_gpu[i].tex&&map_equal(map_gpu[i].key,k))return i;return -1;}
static void map_tick(double dt){
    map_frame++;
    int online=vs_wifi();
    if(online!=map_network_available){
        pthread_mutex_lock(&map_lock);
        map_network_available=online;
        pthread_mutex_unlock(&map_lock);
        map_drag=0;
        if(online){
            /* Keep provider rate-limit/access-block backoff intact. */
            if(map_status==-1||map_status==-5){map_status=0;map_retry=0;}
            map_delay=.10;
        }
    }
    if(online&&ui.page==NAV&&!map_attempted)map_start();
    if(!map_started)return;
    if(ui.page!=NAV){map_shown.valid=0;map_target.valid=0;}
    if(map_delay>0)map_delay-=dt;
    if(map_retry>0)map_retry-=dt;
    if(pthread_mutex_trylock(&map_lock)!=0)return;
    if(!map_ready){pthread_mutex_unlock(&map_lock);return;}
    MapResult r=map_result;map_result.rgba=NULL;map_ready=0;map_busy=0;pthread_mutex_unlock(&map_lock);
    map_status=r.status;
    if(r.status==-5){map_status=0;map_retry=0;}
    else if(r.status==-3)map_retry=3600.;
    else if(r.status==-4&&r.rgba)map_retry=.10; /* display even if disk save failed */
    else if(r.status<0)map_retry=15.;
    else if(r.status==1)map_retry=.10;
    if(!r.rgba)return;
    int i=map_lookup(r.key);
    if(i<0){
        for(int j=0;j<MAP_GPU;j++){
            if(!map_gpu[j].tex){i=j;break;}
            if(map_view_has(map_shown,map_gpu[j].key)||map_view_has(map_target,map_gpu[j].key))continue;
            if(i<0||map_gpu[j].seen<map_gpu[i].seen)i=j;
        }
    }
    if(i<0){stbi_image_free(r.rgba);map_status=-2;map_retry=1.;return;}
    /* Attribute only errors caused by this upload to this tile. */
    for(int j=0;j<8&&glGetError()!=GL_NO_ERROR;j++){}
    GLuint new_tex=0;glGenTextures(1,&new_tex);
    glBindTexture(GL_TEXTURE_2D,new_tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,r.rgba);glBindTexture(GL_TEXTURE_2D,texture);
    stbi_image_free(r.rgba);if(!new_tex||glGetError()!=GL_NO_ERROR){if(new_tex)glDeleteTextures(1,&new_tex);map_status=-1;map_retry=15.;return;}
    if(map_gpu[i].tex)glDeleteTextures(1,&map_gpu[i].tex);
    map_gpu[i].tex=new_tex;
    map_gpu[i].key=r.key;map_gpu[i].seen=map_frame;map_gpu[i].expiry=r.expiry;map_gpu[i].generation=map_generation;
}
static void map_request_one(TileKey k){
    if(!vs_wifi()||!map_started||map_drag||map_delay>0||map_retry>0)return;
    if(pthread_mutex_trylock(&map_lock)!=0)return;
    if(!map_busy){map_request=k;map_pending=map_busy=1;pthread_cond_signal(&map_cond);}
    pthread_mutex_unlock(&map_lock);
}
static void map_close(void){
    if(map_started){pthread_mutex_lock(&map_lock);map_stop=1;pthread_cond_signal(&map_cond);pthread_mutex_unlock(&map_lock);pthread_join(map_thread,NULL);stbi_image_free(map_result.rgba);curl_global_cleanup();}
    for(int i=0;i<MAP_GPU;i++)if(map_gpu[i].tex)glDeleteTextures(1,&map_gpu[i].tex);
}
/* Project a cached tile into the requested view. World coordinates are
 * normalized Web Mercator; only the x coordinate wraps at the antimeridian. */
typedef struct {float x,y,w,h,u0,v0,u1,v1;} MapQuad;
static int map_project(MapView v,TileKey k,MapQuad *q){
    double n=(double)(1<<v.z),kn=(double)(1<<k.z);
    double scale=MAP_SIZE*n/kn;
    double dx=(k.x+.5)/kn-v.cx;
    dx-=floor(dx+.5);
    double a=MAP_X+MAP_W*.5+dx*n*MAP_SIZE-scale*.5;
    double b=MAP_Y+MAP_H*.5+((k.y+.5)/kn-v.cy)*n*MAP_SIZE-scale*.5;
    double xlo=fmax(a,MAP_X),ylo=fmax(b,MAP_Y);
    double xhi=fmin(a+scale,MAP_X+MAP_W),yhi=fmin(b+scale,MAP_Y+MAP_H);
    if(xhi<=xlo||yhi<=ylo)return 0;
    *q=(MapQuad){xlo,ylo,xhi-xlo,yhi-ylo,(xlo-a)/scale,(ylo-b)/scale,(xhi-a)/scale,(yhi-b)/scale};
    return 1;
}
static void map_draw(void){
    MapView v={1,map_zoom,map_cx,map_cy};
    if(!map_target.valid||v.z!=map_target.z||v.cx!=map_target.cx||v.cy!=map_target.cy){
        map_target=v;map_generation++;
    }
    int n=1<<v.z;double cx=v.cx*n,cy=v.cy*n;
    double l=cx-MAP_W/(2*MAP_SIZE),t=cy-MAP_H/(2*MAP_SIZE);
    int x0=(int)floor(l),x1=(int)ceil(l+MAP_W/MAP_SIZE),y0=(int)floor(t),y1=(int)ceil(t+MAP_H/MAP_SIZE);
    TileKey best={0};double bestdist=1e30;map_needed=map_loaded=0;
    int64_t wall=(int64_t)time(NULL);
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        if(y<0||y>=n)continue;
        TileKey k={v.z,((x%n)+n)%n,y};int i=map_lookup(k);map_needed++;
        if(i>=0&&(map_gpu[i].expiry>wall||map_gpu[i].generation==map_generation)){
            map_gpu[i].seen=map_frame;map_loaded++;
        }else{
            double d=(x+.5-cx)*(x+.5-cx)+(y+.5-cy)*(y+.5-cy);
            if(d<bestdist){bestdist=d;best=k;}
        }
    }
    map_loading=map_loaded<map_needed;
    if(map_loading)map_request_one(best);
    rounded(MAP_X,MAP_Y,MAP_W,MAP_H,0,MAPBG);map_count=0;
    /* Paint far zoom levels first, then closest and finally exact tiles.
     * No extra network requests for fallback imagery. */
    for(int distance=4;distance>=0;distance--){
        if(!map_loading&&distance!=0)continue;
        for(int i=0;i<MAP_GPU;i++){
            MapGpu *g=&map_gpu[i];MapQuad q;
            if(!g->tex||abs(g->key.z-v.z)!=distance)continue;
            if(g->expiry<=wall&&g->generation!=map_generation)continue;
            if(!map_project(v,g->key,&q))continue;
            g->seen=map_frame;map_count++;
            glBindTexture(GL_TEXTURE_2D,g->tex);glUniform1i(u_mode,3);
            quad(q.x,q.y,q.w,q.h,q.u0,q.v0,q.u1,q.v1,0);
            glBindTexture(GL_TEXTURE_2D,texture);
        }
    }
    map_shown=v;map_shown.valid=map_count>0;
    if(!map_count){
        char msg[64];snprintf(msg,sizeof(msg),"LOADING MAP %d/%d",map_loaded,map_needed);
        centered(MAP_X+MAP_W/2,MAP_Y+MAP_H/2,16,map_status<0?"MAP UNAVAILABLE":msg,WHITE);
    }
}
