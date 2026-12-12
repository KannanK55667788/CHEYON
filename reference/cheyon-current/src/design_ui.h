/* Native recreation of the supplied HMI. Logical coordinates: 1024 x 600.
 * Vehicle cards are read-only; no commands are sent to hardware. */
#include "assets.h"
#include "vehicle_live.h"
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
static int weather_fahrenheit=0;
static int sample_track=0, sample_play=0, video_full=0, video_selected=0;
static int volume[3]={65,75,50}, track_page=0;
static double sample_pos=0, speed=0,rpm=0;
static char wifi_state[48]="UNKNOWN",ble_state[48]="UNKNOWN";
static double last_status=-1, last_click=-1;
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
    if(w<=0||h<=0)return;radius=fminf(radius,fminf(w,h)*.5f);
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
    case CHEYON:for(int j=0;j<5;j++){float h=5+14*(1-fabsf(j-2)/2.5f);line(x-8+j*4,y-h/2,x-8+j*4,y+h/2,1.8,c);}break;
    default:for(int j=0;j<3;j++){line(x-10,y-7+j*7,x+10,y-7+j*7,1.7,c);rounded(x-5+(j%2)*9,y-10+j*7,6,6,3,c);}break;}
}
static void read_state(const char *path,char *out,size_t n){FILE*f=fopen(path,"r");snprintf(out,n,"UNKNOWN");if(f){if(fgets(out,(int)n,f))out[strcspn(out,"\r\n")]=0;fclose(f);}}
static void header(void){
    text(20,23,13,"V I S T E O N",fg());line(135,11,135,25,1,muted());text(147,23,11,"C H E Y O N",muted());
    char t[16]="--:--";time_t sec=time(NULL);struct tm tmv;if(localtime_r(&sec,&tmv)&&tmv.tm_year>=120)strftime(t,sizeof(t),"%H:%M",&tmv);centered(512,24,15,t,fg());
    text(838,23,11,"BLE",muted());text(866,23,11,!strcmp(ble_state,"CONNECTED")?"ON":"--",accent());text(907,23,11,"NET",muted());text(945,23,11,vs_wifi()?"ON*":"--",accent());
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
    text(500,65,16,weather_fahrenheit?"77 F":"25 C",fg());
    text(500,79,10,"Outdoor sample",muted());
    rounded(590,55,31,24,9,RGB(49,75,130));
    centered(605.5f,71,11,weather_fahrenheit?"C":"F",WHITE);
}
static void home_draw(void){
    char b[64];card(84,44,212,221);text(100,72,12,"SPEED",muted());if(cv_dmask&DG_RPM)snprintf(b,sizeof b,"%d",(int)round(speed));else snprintf(b,sizeof b,"--");text(100,154,64,b,fg());text(229,153,14,"km/h",muted());
    snprintf(b,sizeof b,"GEAR  /  %s",(cv_dmask&DG_GEAR)?gear_names[gear]:"--");text(100,201,10,b,muted());for(int i=0;i<4;i++)pill(100+i*45,215,41,36,gears[i],(cv_dmask&DG_GEAR)&&i==gear);
    card(84,275,212,207);text(100,303,12,"ENGINE RPM",muted());right(280,303,11,"x1000",muted());
    for(int i=0;i<60;i++){float a=(float)(PI+i*PI/60),z=(float)(PI+(i+1)*PI/60);line(190+70*cosf(a),426+70*sinf(a),190+70*cosf(z),426+70*sinf(z),8,i<rpm/7000*60?accent():bordercolor());}
    if(cv_dmask&DG_RPM)snprintf(b,sizeof b,"%.1f",rpm/1000);else snprintf(b,sizeof b,"--");centered(190,427,32,b,fg());centered(190,451,11,(cv_dmask&DG_RPM)?"RPM (live)":"No live RPM",muted());
    card(84,492,101,100);card(195,492,101,100);text(96,514,11,"BATTERY",muted());text(96,549,22,"--%",fg());text(96,573,11,"Deferred",muted());text(207,514,11,"FUEL",muted());if(cv_amask&VT_FUEL){int fuel=(int)round(100.0*cv_analog.fuel/255.0);snprintf(b,sizeof b,"%d%%",fuel);text(207,549,24,b,fg());slider(207,568,65,fuel,100);}else{text(207,549,24,"--%",fg());rounded(207,568,65,5,2,bordercolor());}
    weather_draw();
    image_draw(0,306,99,464,390,0);
    card(306,504,464,88);image_draw(track_art[sample_track],318,521,48,48,1);fit_text(377,539,14,190,track_title[sample_track],fg());fit_text(377,558,11,190,track_artist[sample_track],muted());pill(584,525,46,40,"Prev",0);pill(635,525,58,40,sample_play?"Pause":"Play",1);pill(698,525,58,40,"Next",0);slider(319,582,437,sample_pos,track_dur[sample_track]);
    card(780,44,232,389);text(796,74,12,"NAVIGATION",muted());pill(796,91,56,56,"->",1);text(865,116,25,"-- m",fg());text(865,137,12,"No live route",muted());text(796,170,13,"Phone navigation pending",fg());line(796,366,996,366,1,bordercolor());text(796,389,10,"ETA",muted());text(863,389,10,"LEFT",muted());text(932,389,10,"DIST",muted());text(796,411,14,"--:--",fg());text(863,411,14,"--",fg());text(932,411,14,"--",fg());
    card(780,443,232,149);text(796,470,12,"PHONE",muted());fit_text(796,505,15,199,ble_state,fg());text(796,533,12,"BLE guest link pending",muted());text(796,555,12,"Phone telemetry pending",muted());
}
static int design_map_control(float x,float y){return hit(x,y,96,56,300,92)||hit(x,y,954,56,46,152)||hit(x,y,96,500,904,90);}
static void map_page(void){map_draw();card(96,56,300,92);pill(109,69,64,64,"->",1);text(187,94,25,"-- m",fg());text(187,115,12,"No live route",muted());text(187,134,13,"Phone GPS pending",fg());pill(954,56,46,44,"+",0);pill(954,108,46,44,"-",0);pill(954,160,46,44,"O",0);card(96,500,904,86);text(116,526,10,"ARRIVAL",muted());text(116,553,22,"--:--",GREEN);text(252,526,10,"TIME LEFT",muted());text(252,553,22,"--",fg());text(389,526,10,"DISTANCE",muted());text(389,553,22,"-- km",fg());text(550,531,13,!vs_wifi()?"Network route unavailable":map_loading?"Updating map":map_status<0?"Network/cache error":"Map viewport",fg());text(550,555,12,"No live route or vehicle GPS",muted());arc(953,541,26,360,2,muted());centered(953,546,17,"0",fg());centered(953,561,10,"km/h sim",muted());rounded(84,475,380,22,5,BG);text(94,490,11,"(c) OpenStreetMap contributors / openstreetmap.org/copyright",WHITE);}
static void music_page(void){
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
    if(!bench_video){centered(548,261,24,"Video locked",fg());centered(548,300,14,"Start preview with --bench-video for parked bench testing.",muted());return;}
    if(!video_selected){text(101,79,20,"PeerTube",fg());text(215,78,12,"framatube.org",muted());rounded(630,58,365,44,10,bordercolor());text(646,85,14,"Online backend not linked",muted());centered(548,245,20,"Online catalog unavailable in this native preview",fg());centered(548,273,14,"Local MPEG-1 test playback is available.",muted());pill(418,307,260,48,"Open local test video",1);return;}
    float x=video_full?0:100,y=video_full?0:86,w=video_full?1024:896,h=video_full?600:385;
    rounded(x,y,w,h,0,RGB(0,0,0));if(video_ready){float s=fminf(w/video_w,h/video_h),vw=video_w*s,vh=video_h*s;glBindTexture(GL_TEXTURE_2D,video_tex);glUniform1i(u_mode,3);quad(x+(w-vw)/2,y+(h-vh)/2,vw,vh,0,0,1,1,0);glBindTexture(GL_TEXTURE_2D,texture);}else centered(x+w/2,y+h/2,20,video_error,WHITE);
    if(!video_full){text(101,72,15,"Local MPEG-1 / Silent",fg());pill(878,49,118,31,"Back",0);}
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
static void cheyon_page(void){double t=ch_now();if(ch_epoch<0)ch_epoch=t;ch_audio(t);card(84,44,928,548);text(104,76,22,"Cheyon AI",fg());text(104,95,12,"Voice assistant visualization",muted());right(991,76,12,ch_demo?"DEMO SPEECH":!strcmp(ch_mode,"idle")?"STANDBY":ch_mode,accent());ch_orb(548,295,fmod(t-ch_epoch,120.));char z[64];snprintf(z,sizeof z,"Pitch  %d Hz       Level  %d%%",(int)(ch_hz+.5f),(int)(100*ch_level));centered(548,488,13,z,fg());pill(325,506,218,44,"PCM input (external)",0);pill(554,506,218,44,ch_demo?"Stop demo":"Test animation",1);centered(548,575,11,"Audio stays local. AI conversation backend not connected.",muted());}
static void settings_page(void){const char* tabs[]={"Connectivity","Display","Sound","System"};card(84,44,220,548);card(314,44,698,548);text(106,78,17,"Settings",fg());for(int i=0;i<4;i++)pill(96,95+i*55,196,48,tabs[i],i==settings_tab);text(106,572,11,"Cheyon Link v2",muted());text(338,82,17,tabs[settings_tab],fg());char z[64];
    if(settings_tab==0){text(338,122,15,"Guest network",fg());fit_text(338,144,12,640,wifi_state,muted());line(338,167,988,167,1,bordercolor());text(338,198,15,"Bluetooth LE",fg());fit_text(338,220,12,640,ble_state,muted());line(338,243,988,243,1,bordercolor());text(338,273,15,"Paired phone",fg());text(338,295,12,"Live phone data not linked",muted());text(338,355,12,"Guest network status; no physical Wi-Fi or BLE control.",muted());text(338,375,11,"* A guest default route is not proof of Internet access.",muted());}
    else if(settings_tab==1){text(338,122,15,"Brightness",fg());snprintf(z,sizeof z,"%d%%",brightness);text(338,144,12,z,muted());slider(630,134,342,brightness-10,90);line(338,167,988,167,1,bordercolor());text(338,202,15,"Theme",fg());text(338,224,12,"Light mode for direct sunlight",muted());pill(730,185,116,45,"Dark",!ui.day);pill(855,185,116,45,"Light",ui.day);}
    else if(settings_tab==2){const char *labels[]={"Media","Navigation prompts","Phone calls"};for(int i=0;i<3;i++){float y=110+i*80;text(338,y+12,15,labels[i],fg());snprintf(z,sizeof z,"%d%% (preview)",volume[i]);text(338,y+34,12,z,muted());slider(630,y+22,342,volume[i],100);line(338,y+57,988,y+57,1,bordercolor());}text(338,386,12,"No audio device control in this preview.",muted());}
    else{const char *rows[]={"Bench-testing mode","Target platform","Operating system","Data sources","Software"};const char *details[]={bench_video?"Enabled by command line - parked test only":"Disabled","Raspberry Pi 5 / Debian guest / HDMI host receiver","Debian EGL / OpenGL ES 2.0 software renderer","Live vehicle telemetry; live camera; music samples; live map","CHEYON V2 / Debian HD"};for(int i=0;i<5;i++){float y=112+i*77;text(338,y,15,rows[i],fg());fit_text(338,y+22,12,650,details[i],muted());line(338,y+42,988,y+42,1,bordercolor());}}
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
static void step_ui(double dt){dt=clamp(dt,0,.25);vs_poll();double t=ch_now();if(last_status<0||t-last_status>2){last_status=t;snprintf(wifi_state,sizeof wifi_state,"%s",vs_wifi_label());snprintf(ble_state,sizeof ble_state,"NOT FORWARDED");}cv_poll();gear=(cv_dmask&DG_GEAR)?(int)cv_digital.gear:0;
#ifdef HOST_PREVIEW
cc_gear_update();
#endif
rpm=(cv_dmask&DG_RPM)?cv_digital.rpm:0;speed=dg_speed((unsigned)rpm); if(sample_play){sample_pos+=dt;if(sample_pos>=track_dur[sample_track])next_track(1);}music_tick(dt);if(video_selected)video_tick(dt);map_tick(dt);}
static void draw_ui(int width,int height){aa=1.f/fminf(width/W,height/H);glViewport(0,0,width,height);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glUniform1f(u_aa,aa);if(!video_full){if(ui.day)rounded(0,0,W,H,0,RGB(231,236,246));else image_draw(6,0,0,W,H,1);header();sidebar();}switch(ui.page){case HOME:home_draw();break;case NAV:map_page();break;case MUSIC:music_page();break;case VIDEO:video_page();break;case CAMERA:camera_page();break;case CHEYON:cheyon_page();break;case SETTINGS:settings_page();break;}if(brightness<100)alpha_rect(0,0,W,H,0,0,(100-brightness)*.0065f);}
static void click(float x,float y){double stamp=ch_now();if(last_click>=0&&stamp-last_click<.15)return;last_click=stamp;
#ifdef HOST_PREVIEW
    /* The only permitted control during automatic reverse view is guides. */
    if(ui.page==CAMERA&&hit(x,y,618,542,165,34)){
        cc_guides_enabled=!cc_guides_enabled;
        printf("CAMERA_GUIDES=%s\n",cc_guides_enabled?"ON":"OFF");fflush(stdout);
        return;
    }
    if(cc_reverse)return; /* Do not hide reverse view until fresh non-R gear. */
#endif
    if(!video_full){for(int i=0;i<PAGE_COUNT;i++)if(hit(x,y,8,50+i*76,68,70)){choose_page(i);return;}}
    if(ui.page==HOME){if(hit(x,y,446,46,184,42)){weather_fahrenheit=!weather_fahrenheit;return;}for(int i=0;i<4;i++)if(hit(x,y,100+i*45,215,41,36))return;if(hit(x,y,780,44,232,389))choose_page(NAV);else if(hit(x,y,780,443,232,149))choose_page(SETTINGS);else if(hit(x,y,306,504,270,88))choose_page(MUSIC);else if(hit(x,y,584,525,46,40))next_track(-1);else if(hit(x,y,635,525,58,40))sample_toggle();else if(hit(x,y,698,525,58,40))next_track(1);}
    else if(ui.page==NAV){if(hit(x,y,954,56,46,44)&&map_zoom<18){map_zoom++;map_delay=.1;}else if(hit(x,y,954,108,46,44)&&map_zoom>10){map_zoom--;map_delay=.1;}else if(hit(x,y,954,160,46,44))map_reset();}
    else if(ui.page==MUSIC){if(hit(x,y,686,58,150,40)||hit(x,y,844,58,154,40)){source_online=x>=844;track_page=0;sample_track=source_online?8:0;sample_pos=0;sample_play=0;}else if(hit(x,y,104,454,538,30))sample_pos=clamp((x-104)/538,0,1)*track_dur[sample_track];else if(hit(x,y,240,511,70,58))next_track(-1);else if(hit(x,y,344,506,76,68))sample_toggle();else if(hit(x,y,455,511,70,58))next_track(1);else if(hit(x,y,686,551,150,32))track_page=0;else if(hit(x,y,844,551,154,32))track_page=source_online?1:3;else for(int i=0;i<5&&track_page+i<(source_online?6:8);i++)if(hit(x,y,684,185+i*72,316,68)){choose_track((source_online?8:0)+track_page+i);break;}}
    else if(ui.page==VIDEO&&bench_video){if(!video_selected){if(hit(x,y,418,307,260,48)){video_selected=1;video_attempted=0;}}else if(!video_full&&hit(x,y,878,49,118,31)){ui.video=0;video_selected=0;}else{float by=video_full?496:484;if(hit(x,y,126,by,772,31)&&video_duration>0)video_seek(clamp((x-126)/772,0,.999)*video_duration);else if(hit(x,y,205,by+44,100,40))video_seek(fmax(0,ui.video_s-10));else if(hit(x,y,314,by+44,108,40)){if(!video_ready&&!video_open())return;if(video_eof)video_seek(0);if(!video_eof)ui.video=!ui.video;}else if(hit(x,y,431,by+44,100,40))video_seek(clamp(ui.video_s+10,0,fmax(0,video_duration-.1)));else if(hit(x,y,540,by+44,116,40))video_seek(0);else if(hit(x,y,665,by+44,150,40))video_full=!video_full;}}
    else if(ui.page==CAMERA&&hit(x,y,618,542,165,34))return;
    else if(ui.page==CHEYON&&hit(x,y,554,506,218,44))ch_demo=!ch_demo;
    else if(ui.page==SETTINGS){for(int i=0;i<4;i++)if(hit(x,y,96,95+i*55,196,48)){settings_tab=i;return;}if(settings_tab==1){if(hit(x,y,630,118,342,32))brightness=10+(int)(90*clamp((x-630)/342,0,1));else if(hit(x,y,730,185,116,45))ui.day=0;else if(hit(x,y,855,185,116,45))ui.day=1;}else if(settings_tab==2)for(int i=0;i<3;i++)if(hit(x,y,630,116+i*80,342,32))volume[i]=(int)(100*clamp((x-630)/342,0,1));}
}
static void cleanup_gl(void){
#ifdef HOST_PREVIEW
if(cc_tex)glDeleteTextures(1,&cc_tex);
#endif
map_close();video_close();for(size_t i=0;i<sizeof(images)/sizeof(images[0]);i++)if(images[i].tex)glDeleteTextures(1,&images[i].tex);if(ch_program)glDeleteProgram(ch_program);if(texture)glDeleteTextures(1,&texture);if(prog)glDeleteProgram(prog);}
