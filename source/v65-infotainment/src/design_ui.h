/* Native recreation of the supplied HMI. Logical coordinates: 1024 x 600.
 * Vehicle cards are read-only; no commands are sent to hardware. */
#include "assets.h"
#include "vehicle_live.h"
#ifdef HOST_PREVIEW
#define VN_LOCAL "192.168.100.3"
#define VN_PEER "192.168.100.1"
#include "navigation_live.h"
#include "companion_live.h"
#define COCKPIT_CLOCK_SENDER 1
#include "cockpit_clock.h"
static void cp_media_command(unsigned op);
#include "navigation_arrow.h"
#endif
#include "cheyon_orb.h"
#ifdef HOST_PREVIEW
#include "camera_live.h"
static GLuint cc_tex;
static unsigned char cc_render_raw[CC_BYTES],cc_render_rgb[CC_RGB_BYTES];
static uint64_t cc_render_generation;
static double cc_render_stamp=-100;
static int cc_uploaded;
static int cc_reverse,cc_previous_page=HOME;
/* Fixed visual guide only: no steering or calibrated distance information. */
static int cc_guides_enabled=1;
static int cc_draw_live(float x,float y,float w,float h){
    int changed=cc_copy(cc_render_raw,&cc_render_generation,&cc_render_stamp);
    if(cc_now()-cc_render_stamp>CC_STALE)return 0;
    if(changed||!cc_uploaded){
        cc_rgb(cc_render_rgb,cc_render_raw);
        if(!cc_tex)glGenTextures(1,&cc_tex);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,cc_tex);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        if(!cc_uploaded){
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,CC_W,CC_H,0,GL_RGB,GL_UNSIGNED_BYTE,cc_render_rgb);
        }else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CC_W,CC_H,GL_RGB,GL_UNSIGNED_BYTE,cc_render_rgb);
        glBindTexture(GL_TEXTURE_2D,texture);
        if(glGetError()!=GL_NO_ERROR){cc_uploaded=0;return 0;}cc_uploaded=1;
    }
    /* Preserve complete field of view, no stretch or crop. */
    float scale=fminf(w/CC_W,h/CC_H),iw=CC_W*scale,ih=CC_H*scale;
    glBindTexture(GL_TEXTURE_2D,cc_tex);glUniform1i(u_mode,5);quad(x+(w-iw)/2,y+(h-ih)/2,iw,ih,0,0,1,1,0);glBindTexture(GL_TEXTURE_2D,texture);return 1;
}
#endif
static int gear=0, settings_tab=0, brightness=100, source_online=0;
static int weather_fahrenheit=0, phone_follow=1;
static int doc_slot=-1,doc_page=1;
static GLuint doc_tex;static int doc_w,doc_h;
static const char *const doc_keys[]={"rc","insurance","licence","puc","service"};
static const char *const doc_names[]={"Registration certificate","Insurance","Driving licence","Pollution certificate","Service records"};
static int sample_track=0, sample_play=0, video_full=0, video_selected=0;
static const char *const clip_files[]={"videos/car_showcase.mpg","videos/vehicle_technology.mpg","videos/visteon_showcase.mpg","videos/visteon_exploring_tech.mpg"};
static const char *const clip_names[]={"Car concept demo","Vehicle technology demo","Visteon project demo","Exploring Visteon's Tech"};
static int video_parked(void){return (cv_dmask&(DG_RPM|DG_GEAR))==(DG_RPM|DG_GEAR)&&cv_digital.gear==0&&cv_digital.rpm==0;}
/* Unknown telemetry is not Park. Distinguish missing data from confirmed motion. */
static int park_data_missing(void){return (cv_dmask&(DG_RPM|DG_GEAR))!=(DG_RPM|DG_GEAR);}
static int motion_confirmed(void){return ((cv_dmask&DG_GEAR)&&cv_digital.gear!=0)||((cv_dmask&DG_RPM)&&cv_digital.rpm!=0);}
/* BENCH ONLY: physical motor power isolated, stationary tabletop demonstrator.
 * Marker is in tmpfs; never enabled by voice or persisted across reboot. */
static int static_demo_active(void){
    const char *marker="/dev/shm/cheyon-static-demo";
    if(motion_confirmed()){if(access(marker,F_OK)==0)unlink(marker);return 0;}
    return bench_video && access(marker,F_OK)==0;
}
static int video_allowed(void){return bench_video && (video_parked() || static_demo_active());}

static int volume[4]={65,75,50,80}, track_page=0;
static int voice_enabled=1,sound_loaded=0,sound_save_error=0;
#include "sound_settings.h"

static double sample_pos=0, speed=0,rpm=0;
static char wifi_state[48]="UNKNOWN",ble_state[48]="UNKNOWN";
static double last_status=-1, last_click=-1;
static int internet_check;
static void check_internet_status(void){struct stat st;time_t now=time(NULL);const char *p="/home/visteon/horizon-cheyon-v2/network-check.state";internet_check=0;if(stat(p,&st)||difftime(now,st.st_mtime)>100||difftime(now,st.st_mtime)<-5)return;FILE *f=fopen(p,"r");if(!f)return;char b[32];if(fgets(b,sizeof b,f))internet_check=!strncmp(b,"OK",2)?1:-1;fclose(f);}
static const char *gears[]={"P","R","N","D"},*gear_names[]={"Park","Reverse","Neutral","Drive"};
static const char *track_title[]={"Midnight Coastline","Northern Lights Over the Quiet Valley (Extended Mix)","Rain on Glass","Chrome","Highway Nocturne","Glacier","Amber Streetlights and the Long Drive Home","Still Water","Electric Horizon","Ocean Drive at 3 AM","Soft Focus","Aurora Borealis Suite, Pt. II: The Frozen Lake","Parallel Lines","Tunnel Vision"};
static const char *track_artist[]={"Aurelian Drift","Halcyon Fields","Mira Okonkwo","The Satellite Hours","Aurelian Drift","Halcyon Fields","Mira Okonkwo","The Satellite Hours","Kaito Sound Lab","Lumen Theory","Valerie Moss","Nordlys Ensemble","Kaito Sound Lab","Lumen Theory"};
static const char *track_album[]={"Night Transit","Polar","City Lights","Reflections","Night Transit","Polar","City Lights","Reflections","Jamendo Picks","Late Hours","Lo-Fi Roads","Aurora","Jamendo Picks","Late Hours"};
static const int track_dur[]={228,312,197,254,241,205,276,189,214,263,178,345,232,201};
static const int track_art[]={1,2,3,4,1,2,3,4,4,1,3,2,4,1};
static uint32_t fg(void){return ui.day?RGB(14,23,48):WHITE;}
static uint32_t muted(void){return ui.day?RGB(90,103,135):MUTED;}
static uint32_t accent(void){return ui.day?RGB(47,102,224):CYAN;}
static uint32_t cardcolor(void){return ui.day?RGB(249,251,255):RGB(29,44,79);}
static uint32_t bordercolor(void){return ui.day?RGB(210,220,236):RGB(47,61,94);}
static void alpha_rect(float x,float y,float w,float h,float radius,uint32_t c,float alpha){
    if(w<=0||h<=0)return;
    radius=fminf(radius,fminf(w,h)*.5f);
    glUniform1i(u_mode,0);glUniform2f(u_size,w+2*aa,h+2*aa);glUniform1f(u_radius,radius);
    glUniform4f(u_color,((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,alpha);
    quad(x-aa,y-aa,w+2*aa,h+2*aa,0,0,1,1,0);
}
static void card(float x,float y,float w,float h){
    alpha_rect(x,y+5,w,h,16,RGB(0,0,0),.16f);
    rounded(x,y,w,h,16,bordercolor());
    if(ui.day)rounded(x+1,y+1,w-2,h-2,15,cardcolor());else{glUniform1i(u_mode,6);glUniform2f(u_size,w-2+2*aa,h-2+2*aa);glUniform1f(u_radius,15);color(RGB(41,59,96));quad(x+1-aa,y+1-aa,w-2+2*aa,h-2+2*aa,0,0,1,1,0);}
    alpha_rect(x+2,y+2,w-4,fminf(44,h-4),12,RGB(255,255,255),ui.day?.3f:.025f);
}
static void pill(float x,float y,float w,float h,const char *label,int active){
    rounded(x,y,w,h,12,active?accent():ui.day?RGB(223,231,247):RGB(42,57,91));
    centered(x+w/2,y+h/2+5,13,label,active?WHITE:fg());
}
static void fit_text(float x,float y,float sz,float max,const char *s,uint32_t c){
    char b[192];size_t n=strlen(s);if(n>=sizeof(b))n=sizeof(b)-1;memcpy(b,s,n);b[n]=0;
    if(text_width(sz,b)>max){while(n&&text_width(sz,b)+text_width(sz,"...")>max)b[--n]=0;if(n+3<sizeof(b))strcat(b,"...");}
    text(x,y,sz,b,c);
}
static int asset(int i){
    if(images[i].tried)return images[i].tex!=0;
    images[i].tried=1;const char *dir=getenv("HORIZON_UI_ASSETS");if(!dir)dir="/var/data/horizon_native_design/assets";
    char path[512];if(snprintf(path,sizeof(path),"%s/%s",dir,images[i].name)>=(int)sizeof(path))return 0;
    FILE*f=fopen(path,"rb");if(!f){fprintf(stderr,"Missing UI asset: %s\n",path);return 0;}
    size_t n=(size_t)images[i].w*images[i].h*4;unsigned char *p=malloc(n);if(!p){fclose(f);return 0;}
    int ok=fread(p,1,n,f)==n;fclose(f);if(!ok){free(p);return 0;}
    glGenTextures(1,&images[i].tex);glBindTexture(GL_TEXTURE_2D,images[i].tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,images[i].w,images[i].h,0,GL_RGBA,GL_UNSIGNED_BYTE,p);free(p);glBindTexture(GL_TEXTURE_2D,texture);
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&images[i].tex);images[i].tex=0;return 0;}return 1;
}
static void image_draw(int i,float x,float y,float w,float h,int cover){
    if(!asset(i)){rounded(x,y,w,h,10,cardcolor());centered(x+w/2,y+h/2,12,"Artwork unavailable",muted());return;}
    float iw=images[i].w,ih=images[i].h, u0=0,v0=0,u1=1,v1=1;
    if(cover){float a=w/h,b=iw/ih;if(b>a){float f=a/b;u0=(1-f)/2;u1=1-u0;}else{float f=b/a;v0=(1-f)/2;v1=1-v0;}}
    else{float scale=fminf(w/iw,h/ih);x+=(w-iw*scale)/2;y+=(h-ih*scale)/2;w=iw*scale;h=ih*scale;}
    glBindTexture(GL_TEXTURE_2D,images[i].tex);glUniform1i(u_mode,5);quad(x,y,w,h,u0,v0,u1,v1,0);glBindTexture(GL_TEXTURE_2D,texture);
}
static void slider(float x,float y,float w,double v,double max){rounded(x,y,w,5,2,bordercolor());float f=max>0?(float)clamp(v/max,0,1):0;if(f>0)rounded(x,y,w*f,5,2,accent());rounded(x+w*f-6,y-4,12,12,6,accent());}
static void tmstr(char *out,size_t n,double val){int s=(int)clamp(val,0,359999);snprintf(out,n,"%02d:%02d",s/60,s%60);}
static void page_icon(int p,float x,float y,uint32_t c){
    switch(p){case HOME:line(x-10,y,x,y-10,1.8,c);line(x,y-10,x+10,y,1.8,c);line(x-8,y,x-8,y+10,1.8,c);line(x+8,y,x+8,y+10,1.8,c);line(x-8,y+10,x+8,y+10,1.8,c);break;
    case NAV:line(x-10,y-8,x-3,y-10,1.6,c);line(x-3,y-10,x+3,y-7,1.6,c);line(x+3,y-7,x+10,y-10,1.6,c);line(x+10,y-10,x+10,y+8,1.6,c);line(x+10,y+8,x+3,y+10,1.6,c);line(x+3,y+10,x-3,y+7,1.6,c);line(x-3,y+7,x-10,y+10,1.6,c);line(x-10,y+10,x-10,y-8,1.6,c);line(x-3,y-10,x-3,y+7,1.6,c);line(x+3,y-7,x+3,y+10,1.6,c);break;
    case MUSIC:line(x-2,y+7,x-2,y-10,2,c);line(x-2,y-10,x+9,y-6,2,c);rounded(x-9,y+3,9,7,4,c);break;
    case VIDEO:line(x-10,y-3,x+10,y-3,1.8,c);line(x-10,y-3,x-10,y+10,1.8,c);line(x+10,y-3,x+10,y+10,1.8,c);line(x-10,y+10,x+10,y+10,1.8,c);line(x-10,y-6,x+9,y-12,2,c);break;
    case CAMERA:line(x-11,y-7,x+11,y-7,1.8,c);line(x-11,y+8,x+11,y+8,1.8,c);line(x-11,y-7,x-11,y+8,1.8,c);line(x+11,y-7,x+11,y+8,1.8,c);arc(x,y,5,360,1.8,c);break;
    case CHEYON:for(int j=0;j<5;j++){float h=5+14*(1-fabsf((float)(j-2))/2.5f);if(ch_online&&strcmp(ch_mode,"idle")&&strcmp(ch_mode,"error")){h=4+16*ch_level*(.55f+.45f*sinf((float)ch_now()*9+j));c=accent();}line(x-8+j*4,y-h/2,x-8+j*4,y+h/2,1.8,c);}break;
    default:for(int j=0;j<3;j++){line(x-10,y-7+j*7,x+10,y-7+j*7,1.7,c);rounded(x-5+(j%2)*9,y-10+j*7,6,6,3,c);}break;}
}
static void read_state(const char *path,char *out,size_t n){FILE*f=fopen(path,"r");snprintf(out,n,"UNKNOWN");if(f){if(fgets(out,(int)n,f))out[strcspn(out,"\r\n")]=0;fclose(f);}}
static void header(void){
    text(20,23,13,"V I S T E O N",fg());line(135,11,135,25,1,muted());text(147,23,11,"C H E Y O N",muted());
    char t[16]="--:--";time_t sec=time(NULL);struct tm tmv;if(localtime_r(&sec,&tmv)&&tmv.tm_year>=120)strftime(t,sizeof(t),"%H:%M",&tmv);centered(512,24,15,t,fg());
    text(838,23,11,"BLE",muted());text(866,23,11,!strcmp(ble_state,"CONNECTED")?"ON":!strcmp(ble_state,"PENDING")?"?":!strcmp(ble_state,"READY")?"RDY":"OFF",accent());text(907,23,11,"NET",muted());text(945,23,11,internet_check==1?"ON":internet_check==-1?"OFF":vs_wifi()?"RT":"--",accent());
}
static void sidebar(void){for(int i=0;i<PAGE_COUNT;i++){float y=50+i*76;if(ui.page==i){rounded(8,y,68,70,16,RGB(42,63,113));rounded(0,y+19,4,32,2,accent());}page_icon(i,42,y+23,ui.page==i?accent():muted());centered(42,y+53,11,pages[i],ui.page==i?fg():muted());}}
static void choose_page(int p){video_full=0;set_page(p);if(p==VIDEO)sample_play=0;}
static void choose_track(int t){sample_track=t;sample_pos=0;sample_play=1;}
static void next_track(int d){int start=source_online?8:0,n=source_online?6:8;choose_track(start+(sample_track-start+d+n)%n);}
static void sample_toggle(void){sample_play=!sample_play;}
/* Local preview weather. Tap the compact card to switch C/F.
 * No external weather data source is connected to this native build. */
static void weather_draw(void){
    rounded(446,46,184,42,14,bordercolor());
    rounded(447,47,182,40,13,cardcolor());
    uint32_t cloud=ui.day?RGB(116,145,187):RGB(172,204,247);
    rounded(458,64,32,12,6,cloud);
    rounded(463,57,15,16,8,cloud);
    rounded(474,60,13,13,7,cloud);
    #ifdef HOST_PREVIEW
    char temp[32];if(cp_weather()){double c=cp_temp10/10.0;snprintf(temp,sizeof temp,"%.0f %c",weather_fahrenheit?c*1.8+32:c,weather_fahrenheit?'F':'C');}else snprintf(temp,sizeof temp,"-- %c",weather_fahrenheit?'F':'C');
    text(500,65,16,temp,fg());text(500,79,10,"Phone weather",muted());
#else
    text(500,65,16,"-- C",fg());text(500,79,10,"No live weather",muted());
#endif
    rounded(590,55,31,24,9,RGB(49,75,130));
    centered(605.5f,71,11,weather_fahrenheit?"C":"F",WHITE);
}
#ifdef HOST_PREVIEW
static int nav_active(void){return vn_fresh()&&vn_data.state==1;}
static void nav_tile(float x,float y,float size){
    rounded(x,y,size,size,12,nav_active()?accent():bordercolor());
    vn_arrow(x+size/2,y+size/2,size/27.0f,nav_active()?vn_data.maneuver:0,nav_active()?WHITE:muted());
}
static void nav_values(char *dist,size_t dn,char *trip,size_t tn,char *eta,size_t en){
    if(nav_active()){vn_distance(dist,dn,vn_data.turn);vn_distance(trip,tn,vn_data.trip);snprintf(eta,en,"%lu min",(unsigned long)((vn_data.eta+59U)/60U));}
    else if(vn_fresh()&&vn_data.state==3){snprintf(dist,dn,"Arrived");snprintf(trip,tn,"0 m");snprintf(eta,en,"0 min");}
    else{snprintf(dist,dn,"-- m");snprintf(trip,tn,"-- km");snprintf(eta,en,"-- min");}
}
#endif
static void home_draw(void){
    char b[64];card(84,44,212,221);text(100,72,12,"SPEED",muted());if(cv_rpm_valid())snprintf(b,sizeof b,"%d",(int)round(speed));else snprintf(b,sizeof b,"--");text(100,154,64,b,fg());text(229,153,14,cv_rpm_held()?"HELD":"km/h",cv_rpm_held()?AMBER:muted());
    snprintf(b,sizeof b,"GEAR  /  %s",(cv_dmask&DG_GEAR)?gear_names[gear]:"--");text(100,201,10,b,muted());for(int i=0;i<4;i++)pill(100+i*45,215,41,36,gears[i],(cv_dmask&DG_GEAR)&&i==gear);
    card(84,275,212,207);text(100,303,12,"ENGINE RPM",muted());right(280,303,11,"x1000",muted());
    for(int i=0;i<60;i++){float a=(float)(PI+i*PI/60),z=(float)(PI+(i+1)*PI/60);line(190+70*cosf(a),426+70*sinf(a),190+70*cosf(z),426+70*sinf(z),8,i<rpm/7000*60?accent():bordercolor());}
    if(cv_rpm_valid())snprintf(b,sizeof b,"%.1f",rpm/1000);else snprintf(b,sizeof b,"--");centered(190,427,32,b,fg());centered(190,451,11,cv_rpm_held()?"RPM HELD":cv_rpm_valid()?"RPM (live)":"No live RPM",muted());
    card(84,492,101,100);card(195,492,101,100);text(96,514,11,"BATTERY",muted());if(cv_amask&VT_ADC0){int batt=(int)round(100.0*cv_analog.adc0/255.0);snprintf(b,sizeof b,"%d%%",batt);text(96,549,22,b,fg());slider(96,568,65,batt,100);}else text(96,549,22,"--%",fg());text(96,585,10,"LEVEL",muted());text(207,514,11,"FUEL",muted());if(cv_amask&VT_FUEL){int fuel=(int)round(100.0*cv_analog.fuel/255.0);snprintf(b,sizeof b,"%d%%",fuel);text(207,549,24,b,fg());slider(207,568,65,fuel,100);}else{text(207,549,24,"--%",fg());rounded(207,568,65,5,2,bordercolor());}
    weather_draw();
    image_draw(0,306,99,464,390,0);
    card(306,504,464,88);
#ifdef HOST_PREVIEW
    if(cp_connected()){fit_text(320,533,15,250,cp_music()?cp_string(CP_TITLE):"No phone track",fg());fit_text(320,555,12,250,cp_music()?cp_string(CP_ARTIST):"HARALD connected",muted());pill(584,525,46,40,"Prev",0);pill(635,525,58,40,cp_music()&&cp_playing?"Pause":"Play",1);pill(698,525,58,40,"Next",0);if(cp_music())slider(319,582,437,cp_position,cp_duration?cp_duration:1);}
    else {fit_text(320,540,15,430,"Connect HARALD to play music",fg());fit_text(320,560,12,430,"No phone audio session",muted());}
#else
    {image_draw(track_art[sample_track],318,521,48,48,1);fit_text(377,539,14,190,track_title[sample_track],fg());fit_text(377,558,11,190,track_artist[sample_track],muted());pill(584,525,46,40,"Prev",0);pill(635,525,58,40,sample_play?"Pause":"Play",1);pill(698,525,58,40,"Next",0);slider(319,582,437,sample_pos,track_dur[sample_track]);}
#endif
#ifdef HOST_PREVIEW
    char nd[32],nt[32],ne[32];nav_values(nd,sizeof nd,nt,sizeof nt,ne,sizeof ne);
    card(780,44,232,389);text(796,74,12,"NAVIGATION",muted());nav_tile(796,91,56);fit_text(865,116,25,130,nd,fg());fit_text(865,137,11,130,nav_active()?"NEXT MANEUVER":"NO GUIDANCE",muted());fit_text(796,170,15,200,vn_status(),fg());if(nav_active()||cp_string(CP_ROAD)[0])fit_text(796,195,12,200,cp_string(CP_ROAD)[0]?cp_string(CP_ROAD):"Awaiting road name",muted());
    line(796,366,996,366,1,bordercolor());text(796,389,10,"TIME LEFT",muted());text(902,389,10,"DISTANCE",muted());fit_text(796,411,15,99,ne,fg());fit_text(902,411,15,94,nt,fg());
#else
    card(780,44,232,389);text(796,74,12,"NAVIGATION",muted());pill(796,91,56,56,"->",1);text(865,116,25,"-- m",fg());text(865,137,12,"No live route",muted());text(796,170,13,"Phone navigation pending",fg());line(796,366,996,366,1,bordercolor());text(796,389,10,"ETA",muted());text(863,389,10,"LEFT",muted());text(932,389,10,"DIST",muted());text(796,411,14,"--:--",fg());text(863,411,14,"--",fg());text(932,411,14,"--",fg());
#endif
    card(780,443,232,149);text(796,470,12,"PHONE",muted());fit_text(796,505,15,199,ble_state,fg());
#ifdef HOST_PREVIEW
    text(796,533,12,vn_fresh()?"Navigation data fresh":"Awaiting navigation data",muted());text(796,555,12,cp_connected()?"Phone connected":"Phone not connected",muted());
#else
    text(796,533,12,"BLE guest link pending",muted());text(796,555,12,"Phone telemetry pending",muted());
#endif
}
static int design_map_control(float x,float y){return hit(x,y,96,56,300,92)||hit(x,y,954,56,46,152)||hit(x,y,96,500,904,90);}
#ifdef HOST_PREVIEW
static void cp_project(double lat,double lon,float *x,float *y){double dx=(lon+180.)/360.-map_cx;dx-=round(dx);double my=(1.-asinh(tan(lat*PI/180.))/PI)/2.;double span=MAP_SIZE*(1<<map_zoom);*x=MAP_X+MAP_W/2+dx*span;*y=MAP_Y+MAP_H/2+(my-map_cy)*span;}
static void cp_route_line(float x0,float y0,float x1,float y1){
    /* Liang-Barsky clipping keeps lines inside map viewport. */
    float dx=x1-x0,dy=y1-y0,u=0,v=1,p[4]={-dx,dx,-dy,dy},q[4]={x0-MAP_X-2,MAP_X+MAP_W-2-x0,y0-MAP_Y-2,MAP_Y+MAP_H-2-y0};
    for(int i=0;i<4;i++){if(fabsf(p[i])<1e-8f){if(q[i]<0)return;continue;}float r=q[i]/p[i];if(p[i]<0){if(r>v)return;if(r>u)u=r;}else{if(r<u)return;if(r<v)v=r;}}
    line(x0+u*dx,y0+u*dy,x0+v*dx,y0+v*dy,6,RGB(23,36,64));line(x0+u*dx,y0+u*dy,x0+v*dx,y0+v*dy,3,RGB(38,165,255));
}
#endif
static void map_page(void){
#ifdef HOST_PREVIEW
    if(phone_follow&&!map_drag&&cp_location()){double lat=cp_lat*PI/180.;map_cx=(cp_lon+180.)/360.;map_cy=(1.-asinh(tan(lat))/PI)/2.;}
#endif
    map_draw();
#ifdef HOST_PREVIEW
    if(cp_connected()&&cp_fresh(CP_ROUTE,90)&&cp_route_n>1&&(cp_location()||(vn_fresh()&&vn_data.state==1))){for(unsigned i=1;i<cp_route_n;i++){float ax,ay,bx,by;cp_project(cp_route[i-1].lat,cp_route[i-1].lon,&ax,&ay);cp_project(cp_route[i].lat,cp_route[i].lon,&bx,&by);cp_route_line(ax,ay,bx,by);}}
    if(cp_location()){
        float x,y;cp_project(cp_lat,cp_lon,&x,&y);
        if(x>MAP_X+20&&x<MAP_X+MAP_W-20&&y>MAP_Y+20&&y<MAP_Y+MAP_H-20){
            int paused=cp_pos_paused||!vn_fresh()||vn_data.state!=1||(cp_pos_wheel&&(!(cv_dmask&DG_GEAR)||gear!=3||!(cv_dmask&DG_RPM)||cv_digital.rpm==0));
            uint32_t mc=paused?RGB(240,177,76):RGB(22,146,255);
            rounded(x-15,y-15,30,30,15,RGB(17,32,59));rounded(x-12,y-12,24,24,12,WHITE);rounded(x-9,y-9,18,18,9,mc);
            if(cp_heading_valid){float a=cp_heading*PI/180.,dx=sinf(a),dy=-cosf(a);line(x,y,x+17*dx,y+17*dy,4,WHITE);line(x+17*dx,y+17*dy,x+9*dx-5*dy,y+9*dy+5*dx,3,WHITE);line(x+17*dx,y+17*dy,x+9*dx+5*dy,y+9*dy-5*dx,3,WHITE);}
        }
    }
#endif
    card(96,56,300,92);
#ifdef HOST_PREVIEW
    char nd[32],nt[32],ne[32];nav_values(nd,sizeof nd,nt,sizeof nt,ne,sizeof ne);nav_tile(109,69,64);fit_text(187,94,25,196,nd,fg());fit_text(187,115,12,196,vn_status(),fg());fit_text(187,134,11,196,cp_string(CP_ROAD)[0]?cp_string(CP_ROAD):"Awaiting road name",muted());
#else
    pill(109,69,64,64,"->",1);text(187,94,25,"-- m",fg());text(187,115,12,"No live route",muted());text(187,134,13,"Phone GPS pending",fg());
#endif
    pill(954,56,46,44,"+",0);pill(954,108,46,44,"-",0);pill(954,160,46,44,phone_follow?"F":"O",phone_follow);card(96,500,904,86);text(116,526,10,"ARRIVAL",muted());
#ifdef HOST_PREVIEW
    char arr[16]="--:--";if(cp_location()&&!cp_pos_paused&&vn_fresh())snprintf(arr,sizeof arr,"%02d:%02d",cp_arrival/60,cp_arrival%60);else if(vn_fresh()&&vn_data.state==1){time_t eta=time(NULL)+(time_t)vn_data.eta;struct tm tmv;if(localtime_r(&eta,&tmv))strftime(arr,sizeof arr,"%H:%M",&tmv);}text(116,553,22,arr,GREEN);
#else
    text(116,553,22,"--:--",GREEN);
#endif
    text(252,526,10,"TIME LEFT",muted());text(389,526,10,"DISTANCE",muted());
#ifdef HOST_PREVIEW
    fit_text(252,553,22,125,ne,fg());fit_text(389,553,22,155,nt,fg());
#else
    text(252,553,22,"--",fg());text(389,553,22,"-- km",fg());
#endif
    text(550,531,13,!vs_wifi()?"Map tiles offline":map_status==-3?"Map tile access limited":map_status==-4?"Cache write error":map_status==-2?"Map cache full":map_status<0?"Map download/decode failed":map_loading?"Updating map":"Map viewport",fg());
#ifdef HOST_PREVIEW
    text(550,555,12,cp_location()?(cp_pos_paused||!vn_fresh()?"Tracking paused / last position":vn_data.state==3?"Destination reached":cp_pos_wheel&&(!(cv_dmask&DG_GEAR)||gear!=3||!(cv_dmask&DG_RPM)||cv_digital.rpm==0)?"Wheel stopped / position held":cp_route_n>1?"Live wheel / GPS tracking":"Receiving phone route") : "Awaiting phone position",muted());
#else
    text(550,555,12,"Awaiting phone position",muted());
#endif
    arc(953,541,26,360,2,muted());char sp[16];if(cv_rpm_valid())snprintf(sp,sizeof sp,"%.0f",speed);else strcpy(sp,"--");centered(953,546,17,sp,fg());centered(953,561,10,"km/h",muted());rounded(84,475,380,22,5,BG);text(94,490,11,"(c) OpenStreetMap contributors / openstreetmap.org/copyright",WHITE);}
#ifdef HOST_PREVIEW
static void cp_media_command(unsigned op){
    if(!cp_connected()||op<1||op>6)return;
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return;int f=fcntl(fd,F_GETFL,0);if(f<0||fcntl(fd,F_SETFL,f|O_NONBLOCK)<0){close(fd);return;}
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(5111);a.sin_addr.s_addr=inet_addr(VN_PEER);uint8_t p[]={1,(uint8_t)op};sendto(fd,p,sizeof(p),0,(struct sockaddr*)&a,sizeof(a));close(fd);
}
#endif
static void music_page(void){
#ifdef HOST_PREVIEW
    {
        char t[32];card(84,44,578,548);card(672,44,340,548);
        /* Original two-panel layout, real phone state only. No fake catalog. */
        rounded(104,159,220,220,12,RGB(37,57,95));centered(214,265,54,"MUSIC",accent());centered(214,304,12,"HARALD",WHITE);
        text(348,168,11,"PHONE PLAYBACK",accent());fit_text(348,195,14,290,cp_connected()?"HARALD connected":"Connect HARALD",muted());
        fit_text(348,234,26,294,cp_music()?(cp_string(CP_TITLE)[0]?cp_string(CP_TITLE):"Waiting for title"):"No phone track",fg());
        fit_text(348,260,16,294,cp_music()?cp_string(CP_ARTIST):"Open music on phone",muted());
        for(int i=0;i<36;i++){float h=cp_music()&&cp_playing?9+36*fabsf(sinf((float)(ch_now()*5+i*.83))):8;rounded(348+i*8,313-h/2,4,h,2,accent());}
        text(104,432,12,"Audio output: phone (speaker transport pending)",muted());slider(104,468,538,cp_music()?cp_position:0,cp_music()&&cp_duration?cp_duration:1);
        tmstr(t,sizeof t,cp_music()?cp_position:0);text(104,491,12,t,muted());tmstr(t,sizeof t,cp_music()?cp_duration:0);right(642,491,12,t,muted());
        pill(240,511,70,58,"Prev",0);pill(344,506,76,68,cp_music()&&cp_playing?"Pause":"Play",1);pill(455,511,70,58,"Next",0);
        pill(686,58,312,40,"HARALD / Now playing",1);text(698,130,13,cp_connected()?"Connected via BLE":"Phone not connected",muted());
        if(cp_music()){rounded(684,185,316,84,12,RGB(44,67,126));fit_text(698,216,16,290,cp_string(CP_TITLE),WHITE);fit_text(698,241,12,290,cp_string(CP_ARTIST),WHITE);}
        text(698,315,12,"Select music on your phone.",muted());text(698,337,12,"Playback controls work over BLE.",muted());text(698,365,12,"Phone library and album art not transferred.",muted());return;
    }
#endif
    
    char t[32];card(84,44,578,548);card(672,44,340,548);
    image_draw(track_art[sample_track],104,159,220,220,1);text(348,168,11,source_online?"JAMENDO SAMPLE":"LOCAL SAMPLE",accent());fit_text(348,195,14,290,track_album[sample_track],muted());fit_text(348,234,26,294,track_title[sample_track],fg());fit_text(348,260,16,294,track_artist[sample_track],muted());
    for(int i=0;i<36;i++){float h=sample_play?9+36*fabsf(sinf((float)(sample_pos*5+i*.83))):8+25*fabsf(sinf(i*.83f));rounded(348+i*8,313-h/2,4,h,2,accent());}
    text(104,432,12,"Sample catalog / simulated playback - no audio output",muted());slider(104,468,538,sample_pos,track_dur[sample_track]);tmstr(t,sizeof t,sample_pos);text(104,491,12,t,muted());tmstr(t,sizeof t,track_dur[sample_track]-sample_pos);right(642,491,12,t,muted());pill(240,511,70,58,"Prev",0);pill(344,506,76,68,sample_play?"Pause":"Play",1);pill(455,511,70,58,"Next",0);
    pill(686,58,150,40,"Local",!source_online);pill(844,58,154,40,"Jamendo",source_online);rounded(686,110,312,44,10,bordercolor());text(698,137,13,"Search backend not linked",muted());text(686,174,10,"Original reference sample catalog",muted());
    int start=source_online?8:0,n=source_online?6:8;for(int i=0;i<5&&track_page+i<n;i++){int k=start+track_page+i;float y=185+i*72;if(k==sample_track)rounded(684,y,316,68,12,RGB(44,67,126));image_draw(track_art[k],693,y+9,44,44,1);fit_text(747,y+27,13,205,track_title[k],fg());fit_text(747,y+45,11,205,track_artist[k],muted());}
    pill(686,551,150,32,"Previous",0);pill(844,551,154,32,"More",0);
}
static void video_page(void){
    if(!video_full)card(84,44,928,548);
    if(!video_allowed()){centered(548,261,24,"Video locked",fg());centered(548,300,14,park_data_missing()?"Vehicle data unavailable. Playback paused; other pages available.":"Park with zero RPM and enable --bench-video.",muted());return;}
    if(!video_selected){text(101,79,20,"Local videos",fg());text(101,105,12,static_demo_active()?"STATIC BENCH / motor power isolated / silent clips":"Parked-only / silent prototype clips",muted());for(unsigned i=0;i<sizeof(clip_files)/sizeof(clip_files[0]);i++){int ok=access(clip_files[i],R_OK)==0;card(104,140+i*105,888,90);text(126,175+i*105,18,clip_names[i],fg());text(126,201+i*105,12,ok?"Ready":clip_files[i],muted());pill(820,159+i*105,150,48,ok?"Open":"Missing",ok);}return;}
    float x=video_full?0:100,y=video_full?0:86,w=video_full?1024:896,h=video_full?600:385;
    rounded(x,y,w,h,0,RGB(0,0,0));if(video_ready){float s=fminf(w/video_w,h/video_h),vw=video_w*s,vh=video_h*s;glBindTexture(GL_TEXTURE_2D,video_tex);glUniform1i(u_mode,3);quad(x+(w-vw)/2,y+(h-vh)/2,vw,vh,0,0,1,1,0);glBindTexture(GL_TEXTURE_2D,texture);}else centered(x+w/2,y+h/2,20,video_error,WHITE);
    if(!video_full){text(101,72,15,"Local MPEG-1 / Silent",fg());pill(878,49,118,31,"Back",0);}
    if(static_demo_active())text(110,video_full?25:105,12,"STATIC BENCH - MOTOR POWER ISOLATED",RGB(255,191,64));
    float by=video_full?496:484;alpha_rect(100,by,824,100,12,RGB(7,13,34),.90);slider(126,by+15,772,ui.video_s,video_duration);char a[24],b[24];tmstr(a,sizeof a,ui.video_s);tmstr(b,sizeof b,video_duration);text(126,by+34,12,a,WHITE);right(898,by+34,12,b,WHITE);centered(512,by+34,11,video_eof?"Finished / decode ended":ui.video?"Playing":"Paused",WHITE);pill(205,by+44,100,40,"-10s",0);pill(314,by+44,108,40,ui.video?"Pause":"Play",1);pill(431,by+44,100,40,"+10s",0);pill(540,by+44,116,40,"Restart",0);pill(665,by+44,150,40,video_full?"Exit full":"Fullscreen",0);
}
#ifdef HOST_PREVIEW
static void cc_parking_guides(float x,float y,float w,float h){
    /* Match the live image's aspect-fit rectangle, not its black side bars. */
    float scale=fminf(w/CC_W,h/CC_H),iw=CC_W*scale,ih=CC_H*scale;
    x+=(w-iw)/2; y+=(h-ih)/2;
    const float left[]={.17f,.25f,.32f,.39f};
    const float yy[]={.86f,.69f,.52f,.36f};
    const uint32_t colors[]={RED,AMBER,GREEN};
    for(int i=0;i<3;i++){
        float a=x+iw*left[i],b=x+iw*left[i+1];
        float c=x+iw*(1-left[i]),d=x+iw*(1-left[i+1]);
        float ya=y+ih*yy[i],yb=y+ih*yy[i+1];
        line(a,ya,b,yb,8,RGB(0,0,0));
        line(c,ya,d,yb,8,RGB(0,0,0));
        line(a,ya,c,ya,8,RGB(0,0,0));
        line(a,ya,b,yb,4,colors[i]);
        line(c,ya,d,yb,4,colors[i]);
        line(a,ya,c,ya,4,colors[i]);
    }
}
static void camera_page(void){
    rounded(84,44,928,548,0,RGB(0,0,0));
    int live=cc_draw_live(84,44,928,548);
    if(live&&cc_guides_enabled)cc_parking_guides(84,44,928,548);
    if(!live){centered(548,310,24,"CAMERA UNAVAILABLE",WHITE);centered(548,340,14,"Waiting for fresh camera frames",MUTED);}
    alpha_rect(96,56,260,32,16,0,.75);text(107,77,12,live?"REAR CAMERA / LIVE FEED":"REAR CAMERA / NO LIVE FEED",WHITE);
    alpha_rect(942,56,58,66,12,0,.75);centered(971,75,10,"Gear",WHITE);centered(971,105,24,(cv_dmask&DG_GEAR)?gears[gear]:"--",WHITE);
    alpha_rect(306,538,486,42,20,0,.78);text(322,564,14,"Check surroundings for safety",WHITE);
    pill(618,542,165,34,cc_guides_enabled?"Guides ON":"Guides OFF",cc_guides_enabled);
    if(live&&cc_guides_enabled){alpha_rect(96,96,152,24,8,0,.75);text(104,112,11,"Uncalibrated guides",WHITE);}
}
#else
static void camera_page(void){image_draw(5,84,44,928,548,1);float x=84,y=44;uint32_t cs[]={RED,AMBER,GREEN};float lx[]={250,345,395,425},rx[]={674,579,529,499},ys[]={548,330,215,150};for(int i=0;i<3;i++){line(x+lx[i],y+ys[i],x+lx[i+1],y+ys[i+1],5,cs[i]);line(x+rx[i],y+ys[i],x+rx[i+1],y+ys[i+1],5,cs[i]);}alpha_rect(96,56,260,32,16,0,.75);text(107,77,12,"REAR CAMERA / SIMULATED FEED",WHITE);alpha_rect(942,56,58,66,12,0,.75);centered(971,75,10,"Gear",WHITE);centered(971,105,24,(cv_dmask&DG_GEAR)?gears[gear]:"--",WHITE);alpha_rect(306,538,486,42,20,0,.78);text(322,564,14,"Check surroundings for safety",WHITE);pill(618,542,165,34,"Gear read only",0);}
#endif
/* Bounded transcript layout, same-user atomic IPC, no render-thread network I/O. */
static char ch_heard[601],ch_reply[601];
static void ch_read_conversation(double now){
    static double last=-100;if(now-last<.2)return;last=now;
    ch_heard[0]=ch_reply[0]=0;
    FILE *f=fopen("voice-runtime/conversation.state","r");if(!f)return;
    char stamp[64];double t;
    if(fgets(stamp,sizeof stamp,f)&&sscanf(stamp,"%lf",&t)==1&&isfinite(t)&&now-t>=-.1&&now-t<1.0){
        if(fgets(ch_heard,sizeof ch_heard,f))ch_heard[strcspn(ch_heard,"\r\n")]=0;
        /* Consume trailing newline if first field reaches its maximum length. */
        if(strlen(ch_heard)==600){int c=fgetc(f);if(c!='\n'&&c!=EOF)ungetc(c,f);}
        if(fgets(ch_reply,sizeof ch_reply,f))ch_reply[strcspn(ch_reply,"\r\n")]=0;
    }fclose(f);
}
static void ch_wrap(float x,float y,float width,const char *src,uint32_t c,int maxlines){
    const char *p=src;char linebuf[160];
    for(int row=0;row<maxlines&&*p;row++){
        while(*p==' ')p++;
        if(!*p)break;
        size_t n=0,lastspace=0;
        while(p[n]&&n<sizeof linebuf-5){linebuf[n]=p[n];linebuf[n+1]=0;if(text_width(15,linebuf)>width-24)break;if(p[n]==' ')lastspace=n;n++;}
        if(p[n]&&lastspace&&n>lastspace)n=lastspace;
        if(!n)n=1;
        memcpy(linebuf,p,n);linebuf[n]=0;p+=n;
        if(row==maxlines-1&&*p)strcat(linebuf,"...");
        text(x,y+row*22,15,linebuf,c);
    }
}
static void cheyon_page(void){
    double t=ch_now();if(ch_epoch<0)ch_epoch=t;ch_read_conversation(t);
    card(84,44,928,548);text(104,76,22,"CHEYON AI",fg());text(104,98,12,"Local automotive voice assistant",muted());
    const char *status=!voice_enabled?"VOICE DISABLED":!ch_online?"VOICE ENGINE OFFLINE":!strcmp(ch_mode,"listening")?"LISTENING":!strcmp(ch_mode,"thinking")?"THINKING":!strcmp(ch_mode,"ready")?"PREPARING PLAYBACK":!strcmp(ch_mode,"speaking")?"SPEAKING":!strcmp(ch_mode,"error")?"AUDIO ERROR":"STANDBY";
    right(991,76,13,status,accent());ch_orb(292,286,fmod(t-ch_epoch,120.));
    centered(292,424,17,status,fg());centered(292,448,12,"Bluetooth audio via HARALD",muted());
    card(492,116,500,195);text(512,144,13,"YOU SAID",accent());
    ch_wrap(512,173,460,ch_heard[0]?ch_heard:"Speak into your Bluetooth microphone.",fg(),6);
    card(492,323,500,220);text(512,352,13,"CHEYON REPLY",accent());
    ch_wrap(512,381,460,ch_reply[0]?ch_reply:"Your response will appear here.",fg(),7);
    pill(184,478,216,44,voice_enabled?"CHEYON ON":"CHEYON OFF",voice_enabled);
    centered(548,575,11,"Hands-free / no wake word / AI runs on Raspberry Pi",muted());
}
#ifdef HOST_PREVIEW
static int cp_pending(void){return cp_fresh(CP_LINK,6)&&cp_link==3;}
static void cp_approval(unsigned op){
    if(!cp_pending()||cc_reverse)return;
    int fd=socket(AF_INET,SOCK_DGRAM,0);if(fd<0)return;
    struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(5111);a.sin_addr.s_addr=inet_addr(VN_PEER);
    uint8_t p[6]={1,(uint8_t)op};for(int i=0;i<4;i++)p[2+i]=(uint8_t)(cp_approval_nonce>>(8*i));
    sendto(fd,p,sizeof p,0,(struct sockaddr*)&a,sizeof a);close(fd);
}
static void doc_close(void){if(doc_tex)glDeleteTextures(1,&doc_tex);doc_tex=0;doc_slot=-1;doc_page=1;}
static void doc_path(char *p,size_t n,int slot,int page){snprintf(p,n,"documents/%s/page-%d.png",doc_keys[slot],page);}
static int doc_exists(int slot,int page){char p[128];doc_path(p,sizeof p,slot,page);return access(p,R_OK)==0;}
static void doc_open(int slot,int page){
    if(!video_parked()||slot<0||slot>=5||page<1||page>8)return;
    char p[128];doc_path(p,sizeof p,slot,page);if(access(p,R_OK))return;
    int channels,w,h;if(!stbi_info(p,&w,&h,&channels)||w<1||h<1||w>1600||h>1600)return;
    unsigned char *pixels=stbi_load(p,&w,&h,&channels,4);if(!pixels)return;
    doc_close();glGenTextures(1,&doc_tex);glBindTexture(GL_TEXTURE_2D,doc_tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);glBindTexture(GL_TEXTURE_2D,texture);stbi_image_free(pixels);doc_slot=slot;doc_page=page;doc_w=w;doc_h=h;
}
static void documents_page(void){
    if(!video_parked()){centered(663,285,20,park_data_missing()?"Vehicle data unavailable - documents hidden":"Park with zero RPM to view documents",fg());return;}
    if(doc_slot<0){text(338,111,12,"Upload from HARALD / Vehicle / Vehicle documents",muted());for(int i=0;i<5;i++){float y=135+i*75;card(338,y,650,64);text(350,y+25,15,doc_names[i],fg());pill(844,y+8,130,46,doc_exists(i,1)?"Open":"Empty",doc_exists(i,1));}text(338,550,12,"BLE upload / bench sample documents only",muted());return;}
    text(338,110,15,doc_names[doc_slot],fg());pill(856,90,132,35,"Close",0);
    float sc=fminf(640.f/doc_w,390.f/doc_h),w=doc_w*sc,h=doc_h*sc;glBindTexture(GL_TEXTURE_2D,doc_tex);glUniform1i(u_mode,5);quad(663-w/2,320-h/2,w,h,0,0,1,1,0);glBindTexture(GL_TEXTURE_2D,texture);
    char z[32];snprintf(z,sizeof z,"Page %d",doc_page);centered(663,560,13,z,fg());pill(338,535,136,44,"Previous",doc_page>1);pill(852,535,136,44,"Next",doc_exists(doc_slot,doc_page+1));
}
static void doc_click(float x,float y){if(!video_parked())return;if(doc_slot<0){for(int i=0;i<5;i++)if(hit(x,y,338,135+i*75,650,64)){doc_open(i,1);return;}}else if(hit(x,y,856,90,132,35))doc_close();else if(hit(x,y,338,535,136,44))doc_open(doc_slot,doc_page-1);else if(hit(x,y,852,535,136,44))doc_open(doc_slot,doc_page+1);}
static void approval_overlay(void){if(!cp_pending()||cc_reverse)return;alpha_rect(0,0,W,H,0,RGB(0,0,0),.75);card(220,154,584,292);centered(512,215,25,"Allow phone connection?",fg());centered(512,252,15,"A BLE device requests access to vehicle data.",muted());centered(512,281,13,"Bench approval only - not encrypted pairing.",muted());pill(278,330,210,64,"Reject",0);pill(536,330,210,64,"Allow",1);}
#endif
static void settings_page(void){const char* tabs[]={"Connectivity","Display","Sound","System","Documents"};card(84,44,220,548);card(314,44,698,548);text(106,78,17,"Settings",fg());for(int i=0;i<5;i++)pill(96,95+i*55,196,48,tabs[i],i==settings_tab);text(106,572,11,"CHEYON V59",muted());text(338,82,17,tabs[settings_tab],fg());char z[64];
    if(settings_tab==0){text(338,122,15,"Guest Ethernet / eth0",fg());fit_text(338,144,12,640,wifi_state,muted());line(338,167,988,167,1,bordercolor());text(338,198,15,"Bluetooth LE",fg());fit_text(338,220,12,640,ble_state,muted());line(338,243,988,243,1,bordercolor());text(338,273,15,"Phone session",fg());text(338,295,12,!strcmp(ble_state,"CONNECTED")?"BLE link active (bench)":!strcmp(ble_state,"PENDING")?"Waiting for approval":!strcmp(ble_state,"DENIED")?"Rejected / reconnect":"No connected phone",muted());text(338,350,12,"QNX host controls Bluetooth; guest Ethernet is separate.",muted());text(338,375,12,cp_connected()?(cp_fresh(CP_ROAD,25)||cp_fresh(CP_MEDIA,15)?"Companion messages received":"Waiting for phone companion packets"):"No authorized companion session",muted());text(338,402,12,"HTTPS probe checks external connectivity separately from BLE.",muted());text(338,430,12,"BLE approval is bench-only; document transfer is unencrypted.",muted());}
    else if(settings_tab==1){text(338,122,15,"Brightness",fg());snprintf(z,sizeof z,"%d%%",brightness);text(338,144,12,z,muted());slider(630,134,342,brightness-10,90);line(338,167,988,167,1,bordercolor());text(338,202,15,"Theme",fg());text(338,224,12,"Light mode for direct sunlight",muted());pill(730,185,116,45,"Dark",!ui.day);pill(855,185,116,45,"Light",ui.day);}
    else if(settings_tab==2){const char *labels[]={"HARALD media","Navigation prompts","Phone call volume","CHEYON speech"};for(int i=0;i<4;i++){float y=108+i*76;text(338,y+12,15,labels[i],fg());snprintf(z,sizeof z,"%d%%",volume[i]);text(338,y+34,12,z,muted());slider(630,y+22,342,volume[i],100);line(338,y+57,988,y+57,1,bordercolor());}
        text(338,424,15,"CHEYON voice assistant",fg());pill(730,410,242,44,voice_enabled?"Enabled":"Disabled",voice_enabled);
        text(338,478,12,sound_save_error?"Settings write failed - retry":"Saved preferences; applied by approved HARALD V59.",muted());
        text(338,502,12,"Navigation speech pauses during AI sessions; call volume is Android-controlled.",muted());
        text(338,526,12,"Phone must be connected. No local Debian audio device.",muted());}
#ifdef HOST_PREVIEW
    else if(settings_tab==4){documents_page();}
#endif
    else{const char *rows[]={"Parked video mode","Target platform","Operating system","Data sources","Software"};const char *details[]={bench_video?"Enabled - requires fresh Park gear and zero RPM":"Disabled","Raspberry Pi 5 / Debian guest / HDMI host receiver","Debian EGL / OpenGL ES 2.0 software renderer","Live sensors, camera, BLE guidance and companion data","CHEYON / V51.1 companion"};for(int i=0;i<5;i++){float y=112+i*77;text(338,y,15,rows[i],fg());fit_text(338,y+22,12,650,details[i],muted());line(338,y+42,988,y+42,1,bordercolor());}}
}
#ifdef HOST_PREVIEW
static void cc_gear_update(void){
    if(!(cv_dmask&DG_GEAR))return;
    if(gear==1){
        if(!cc_reverse){cc_previous_page=ui.page;cc_reverse=1;printf("CAMERA_REVERSE_ENTER previous=%d\n",cc_previous_page);fflush(stdout);}
        if(ui.page!=CAMERA)choose_page(CAMERA);
    }else if(cc_reverse){cc_reverse=0;choose_page(cc_previous_page);printf("CAMERA_REVERSE_EXIT page=%d\n",cc_previous_page);fflush(stdout);}
}
#endif
#ifdef HOST_PREVIEW
#include "voice_bridge.h"
#endif
static void step_ui(double dt){sound_load();dt=clamp(dt,0,.25);vs_poll();double t=ch_now();if(last_status<0||t-last_status>2){last_status=t;check_internet_status();snprintf(wifi_state,sizeof wifi_state,"%s / %s",vs_wifi()?"ROUTE READY":"NO ROUTE",internet_check==1?"HTTPS OK":internet_check==-1?"HTTPS FAILED":"Internet unverified");snprintf(ble_state,sizeof ble_state,"OFFLINE");}cv_poll();
#ifdef HOST_PREVIEW
    vn_poll();cp_poll();cockpit_clock_send();snprintf(ble_state,sizeof ble_state,"%s",cp_connected()?"CONNECTED":cp_fresh(CP_LINK,6)?(cp_link==1?"READY":cp_link==3?"PENDING":cp_link==4?"DENIED":"OFFLINE"):"OFFLINE");
#endif
    gear=(cv_dmask&DG_GEAR)?(int)cv_digital.gear:0;
(void)static_demo_active();
#ifdef HOST_PREVIEW
cc_gear_update();voice_bridge_tick();
#endif
if(doc_slot>=0&&(motion_confirmed()||ui.page!=SETTINGS||settings_tab!=4||cp_pending()))doc_close();
rpm=cv_rpm_valid()?cv_display_rpm:0;speed=dg_speed((unsigned)rpm); if(sample_play){sample_pos+=dt;if(sample_pos>=track_dur[sample_track])next_track(1);}music_tick(dt);if(!video_allowed()&&video_selected){ui.video=0;video_full=0;video_acc=0;if(motion_confirmed()){video_selected=0;video_close();}}
    /* Never decode while Park cannot be verified. Retain selection during a sensor gap. */
    if(video_selected&&video_allowed())video_tick(dt);
    map_tick(dt);}
static void draw_ui(int width,int height){ch_audio(ch_now());if(!voice_enabled){ch_level=0;ch_target=0;strcpy(ch_mode,"idle");}aa=1.f/fminf(width/W,height/H);glViewport(0,0,width,height);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glUniform1f(u_aa,aa);if(!video_full){if(ui.day)rounded(0,0,W,H,0,RGB(231,236,246));else image_draw(6,0,0,W,H,1);header();sidebar();}switch(ui.page){case HOME:home_draw();break;case NAV:map_page();break;case MUSIC:music_page();break;case VIDEO:video_page();break;case CAMERA:camera_page();break;case CHEYON:cheyon_page();break;case SETTINGS:settings_page();break;}
#ifdef HOST_PREVIEW
approval_overlay();
#endif
if(brightness<100)alpha_rect(0,0,W,H,0,0,(100-brightness)*.0065f);}
static void click(float x,float y){double stamp=ch_now();if(last_click>=0&&stamp-last_click<.15)return;last_click=stamp;
#ifdef HOST_PREVIEW
    /* The only permitted control during automatic reverse view is guides. */
    if(ui.page==CAMERA&&hit(x,y,618,542,165,34)){
        cc_guides_enabled=!cc_guides_enabled;
        printf("CAMERA_GUIDES=%s\n",cc_guides_enabled?"ON":"OFF");fflush(stdout);
        return;
    }
    if(cc_reverse)return; /* Do not hide reverse view until fresh non-R gear. */
    if(cp_pending()&&!cc_reverse){if(hit(x,y,278,330,210,64))cp_approval(11);else if(hit(x,y,536,330,210,64))cp_approval(10);return;}
#endif
    if(!video_full){for(int i=0;i<PAGE_COUNT;i++)if(hit(x,y,8,50+i*76,68,70)){choose_page(i);return;}}
    if(ui.page==HOME){
#ifdef HOST_PREVIEW
if(hit(x,y,584,525,46,40)){cp_media_command(1);return;}if(hit(x,y,635,525,58,40)){cp_media_command(2);return;}if(hit(x,y,698,525,58,40)){cp_media_command(3);return;}if(hit(x,y,306,504,464,88)){choose_page(MUSIC);return;}
#endif
if(hit(x,y,446,46,184,42)){weather_fahrenheit=!weather_fahrenheit;return;}for(int i=0;i<4;i++)if(hit(x,y,100+i*45,215,41,36))return;if(hit(x,y,780,44,232,389))choose_page(NAV);else if(hit(x,y,780,443,232,149))choose_page(SETTINGS);else if(hit(x,y,306,504,270,88))choose_page(MUSIC);else if(hit(x,y,584,525,46,40))next_track(-1);else if(hit(x,y,635,525,58,40))sample_toggle();else if(hit(x,y,698,525,58,40))next_track(1);}
    else if(ui.page==NAV){if(hit(x,y,954,56,46,44)&&map_zoom<18){map_zoom++;map_delay=.1;}else if(hit(x,y,954,108,46,44)&&map_zoom>10){map_zoom--;map_delay=.1;}else if(hit(x,y,954,160,46,44)){phone_follow=!phone_follow;map_delay=.10;}}
    else if(ui.page==MUSIC){
#ifdef HOST_PREVIEW
if(hit(x,y,240,511,70,58))cp_media_command(1);else if(hit(x,y,344,506,76,68))cp_media_command(2);else if(hit(x,y,455,511,70,58))cp_media_command(3);return;
#endif
if(hit(x,y,686,58,150,40)||hit(x,y,844,58,154,40)){source_online=x>=844;track_page=0;sample_track=source_online?8:0;sample_pos=0;sample_play=0;}else if(hit(x,y,104,454,538,30))sample_pos=clamp((x-104)/538,0,1)*track_dur[sample_track];else if(hit(x,y,240,511,70,58))next_track(-1);else if(hit(x,y,344,506,76,68))sample_toggle();else if(hit(x,y,455,511,70,58))next_track(1);else if(hit(x,y,686,551,150,32))track_page=0;else if(hit(x,y,844,551,154,32))track_page=source_online?1:3;else for(int i=0;i<5&&track_page+i<(source_online?6:8);i++)if(hit(x,y,684,185+i*72,316,68)){choose_track((source_online?8:0)+track_page+i);break;}}
    else if(ui.page==VIDEO&&video_allowed()){if(!video_selected){for(unsigned i=0;i<sizeof(clip_files)/sizeof(clip_files[0]);i++)if(hit(x,y,104,140+i*105,888,90)&&access(clip_files[i],R_OK)==0){video_close();video_path=clip_files[i];video_selected=1;video_attempted=0;ui.video_s=0;ui.video=0;break;}}else if(!video_full&&hit(x,y,878,49,118,31)){ui.video=0;video_selected=0;}else{float by=video_full?496:484;if(hit(x,y,126,by,772,31)&&video_duration>0)video_seek(clamp((x-126)/772,0,.999)*video_duration);else if(hit(x,y,205,by+44,100,40))video_seek(fmax(0,ui.video_s-10));else if(hit(x,y,314,by+44,108,40)){if(!video_ready&&!video_open())return;if(video_eof)video_seek(0);if(!video_eof)ui.video=!ui.video;}else if(hit(x,y,431,by+44,100,40))video_seek(clamp(ui.video_s+10,0,fmax(0,video_duration-.1)));else if(hit(x,y,540,by+44,116,40))video_seek(0);else if(hit(x,y,665,by+44,150,40))video_full=!video_full;}}
    else if(ui.page==CAMERA&&hit(x,y,618,542,165,34))return;
    else if(ui.page==CHEYON){if(hit(x,y,184,478,216,44)){voice_enabled=!voice_enabled;sound_save();}return;}
    else if(ui.page==SETTINGS){for(int i=0;i<5;i++)if(hit(x,y,96,95+i*55,196,48)){settings_tab=i;doc_close();return;}if(settings_tab==4){doc_click(x,y);return;}if(settings_tab==1){if(hit(x,y,630,118,342,32))brightness=10+(int)(90*clamp((x-630)/342,0,1));else if(hit(x,y,730,185,116,45))ui.day=0;else if(hit(x,y,855,185,116,45))ui.day=1;}else if(settings_tab==2){if(hit(x,y,730,410,242,44)){voice_enabled=!voice_enabled;sound_save();}else for(int i=0;i<4;i++)if(hit(x,y,630,114+i*76,342,32)){volume[i]=(int)(100*clamp((x-630)/342,0,1)+.5);sound_save();break;}}}
}
static void cleanup_gl(void){
#ifdef HOST_PREVIEW
if(cc_tex){glDeleteTextures(1,&cc_tex);}
doc_close();
#endif
map_close();video_close();for(size_t i=0;i<sizeof(images)/sizeof(images[0]);i++)if(images[i].tex)glDeleteTextures(1,&images[i].tex);if(ch_program)glDeleteProgram(ch_program);if(texture)glDeleteTextures(1,&texture);if(prog)glDeleteProgram(prog);}
