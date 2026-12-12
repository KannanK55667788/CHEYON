/* Minimal CPU backend for the specific primitives used by GALAXY V2.
 * Not a general OpenGL implementation. Pixel coordinates are top-left. */
#define FW 800
#define FH 480
static unsigned char framebuffer[FH][FW][3];
static unsigned char *font_pixels,*galaxy_pixels,*car_pixels;
static int u_mode=1,u_size=2,u_radius=3,u_scene=4,u_color=5;
static int texture=1,car_texture=2,galaxy_texture=3;
static int mode,bound=1,additive;
static float sw,sh,rad,scene,cr=1,cg=1,cb=1,ca=1,aa=1;
#define GL_TEXTURE_2D 0
#define GL_SRC_ALPHA 1
#define GL_ONE 2
#define GL_ONE_MINUS_SRC_ALPHA 3
#define GL_TRIANGLE_STRIP 4
typedef int GLenum;
static inline float minf(float x,float y){return x<y?x:y;}
static inline float maxf(float x,float y){return x>y?x:y;}
static inline float sat(float x){return minf(1,maxf(0,x));}
static inline float smooth(float lo,float hi,float x){float t=sat((x-lo)/(hi-lo));return t*t*(3-2*t);}
static inline float mixf(float x,float y,float t){return x+(y-x)*t;}
static inline void pixel(int x,int y,float r,float g,float b,float a,int add){
    if(a<=0)return;
    unsigned char *p=framebuffer[y][x];float k=add?1:1-a;
    p[0]=(unsigned char)minf(255,maxf(0,p[0]*k+255*r*a+.5f));
    p[1]=(unsigned char)minf(255,maxf(0,p[1]*k+255*g*a+.5f));
    p[2]=(unsigned char)minf(255,maxf(0,p[2]*k+255*b*a+.5f));
}
static void glUniform1i(int loc,int v){if(loc==u_mode)mode=v;}
static void glUniform1f(int loc,float v){if(loc==u_radius)rad=v;}
static void glUniform2f(int loc,float x,float y){if(loc==u_size){sw=x;sh=y;}else if(loc==u_scene)scene=x;}
static void glUniform4f(int loc,float r,float g,float b,float a){(void)loc;cr=r;cg=g;cb=b;ca=a;}
static void glBindTexture(int target,int tex){(void)target;bound=tex;}
static void glBlendFunc(int src,int dst){(void)src;additive=dst==GL_ONE;}
static inline void sample(const unsigned char *data,int w,int h,int n,float u,float v,float out[4]){
    float x=maxf(0,minf(w-1,u*w-.5f)),y=maxf(0,minf(h-1,v*h-.5f));
    int x0=(int)x,y0=(int)y,x1=x0+1<w?x0+1:x0,y1=y0+1<h?y0+1:y0;float dx=x-x0,dy=y-y0;
    const unsigned char *a=data+(y0*w+x0)*n,*b=data+(y0*w+x1)*n,*c=data+(y1*w+x0)*n,*d=data+(y1*w+x1)*n;
    for(int i=0;i<n;i++)out[i]=mixf(mixf(a[i],b[i],dx),mixf(c[i],d[i],dx),dy)*(1.f/255);
}
static void sky(void){
    float m1[FW],m2[FW],k[200];
    for(int x=0;x<FW;x++){float a=(x+.5f+scene)/1200.f*6.2831853f;m1[x]=166-14*sinf(a*3+.5f)-9*sinf(a*7+1.3f)-4*sinf(a*17+2.1f);m2[x]=186-8*sinf(a*5+2)-5*sinf(a*11+.7f)-2*sinf(a*23);}
    for(int y=0;y<200;y++)k[y]=powf((y+.5f)/200.f,1.8f);
    for(int y=0;y<FH;y++)for(int x=0;x<FW;x++){
        float r,g,b;
        if(y<200){float f=k[y],dx=x+.5f-400,dy=y+.5f-200;float q=maxf(0,1-sqrtf(dx*dx+dy*dy)/380);q*=q;r=mixf(.004f,.078f,f)+.13f*q;g=mixf(.012f,.251f,f)+.24f*q;b=mixf(.035f,.498f,f)+.42f*q;f=smooth(m1[x]-.5f,m1[x]+.5f,y+.5f);r=mixf(r,.043f,f);g=mixf(g,.122f,f);b=mixf(b,.27f,f);f=smooth(m2[x]-.5f,m2[x]+.5f,y+.5f);r=mixf(r,.016f,f);g=mixf(g,.043f,f);b=mixf(b,.11f,f);}
        else {float f=sat((y+.5f-200)/200);r=mixf(.043f,.008f,f);g=mixf(.133f,.027f,f);b=mixf(.314f,.075f,f);}
        framebuffer[y][x][0]=(unsigned char)(255*sat(r)+.5f);framebuffer[y][x][1]=(unsigned char)(255*sat(g)+.5f);framebuffer[y][x][2]=(unsigned char)(255*sat(b)+.5f);
    }
}
static void vignette(void){
    static unsigned char mask[FH][FW];static int ready;
    if(!ready){for(int y=0;y<FH;y++)for(int x=0;x<FW;x++){float u=(x+.5f)/FW,v=(y+.5f)/FH,dx=(u-.5f)/.75f,dy=(v-.48f)/.70f;float a=maxf(.85f*smooth(.55f,1,sqrtf(dx*dx+dy*dy)),maxf(.92f*smooth(.81f,1,v),.70f*(1-smooth(0,.15f,v))));mask[y][x]=(unsigned char)(a*255+.5f);}ready=1;}
    for(int y=0;y<FH;y++)for(int x=0;x<FW;x++)pixel(x,y,.004f,.012f,.039f,mask[y][x]*(1.f/255),0);
}
static void quad(float x,float y,float w,float h,float l,float t,float r,float b,float angle){
    if(w<=0||h<=0)return;
    if(mode==6){sky();return;}if(mode==8){vignette();return;}
    float cx=x+w*.5f,cy=y+h*.5f,c=cosf(angle),s=sinf(angle),hw=(fabsf(c)*w+fabsf(s)*h)*.5f,hh=(fabsf(s)*w+fabsf(c)*h)*.5f;
    int x0=(int)maxf(0,floorf(cx-hw)),x1=(int)minf(FW,ceilf(cx+hw)),y0=(int)maxf(0,floorf(cy-hh)),y1=(int)minf(FH,ceilf(cy+hh));
    for(int iy=y0;iy<y1;iy++)for(int ix=x0;ix<x1;ix++){
        float dx=ix+.5f-cx,dy=iy+.5f-cy,u=(dx*c+dy*s)/w+.5f,v=(-dx*s+dy*c)/h+.5f;
        if(u<0||u>=1||v<0||v>=1)continue;
        float a=ca,rr=cr,gg=cg,bb=cb, q[4];
        switch(mode){
        case 0:{float px=fabsf((u-.5f)*sw)-(sw*.5f-aa-rad),py=fabsf((v-.5f)*sh)-(sh*.5f-aa-rad);float mx=maxf(px,0),my=maxf(py,0);float d=sqrtf(mx*mx+my*my)+minf(maxf(px,py),0)-rad;a*=1-smooth(-.5f*aa,.5f*aa,d);break;}
        case 2:sample(font_pixels,1024,1024,1,mixf(l,r,u),mixf(t,b,v),q);a*=q[0];break;
        case 4:break;
        case 5:if(bound!=car_texture)continue;sample(car_pixels,256,282,4,mixf(l,r,u),mixf(t,b,v),q);rr*=q[0];gg*=q[1];bb*=q[2];a*=q[3];break;
        case 7:{float xx=2*u-1,yy=2*v-1,dd=maxf(0,1-sqrtf(xx*xx+yy*yy));a*=dd*dd;break;}
        case 10:{float xx=2*u-1,yy=2*v-1,d=xx*xx+yy*yy;if(d>=1)continue;a*=1-smooth(.77f,1,sqrtf(d));sample(galaxy_pixels,GALAXY_N,GALAXY_N,3,mixf(l,r,u),mixf(t,b,v),q);rr*=q[0];gg*=q[1];bb*=q[2];break;}
        default:continue;
        }
        pixel(ix,iy,rr,gg,bb,a,additive);
    }
}
/* Half-open scanline triangles: shared strip edges are not drawn twice. */
static void mesh(const float *xy,int n,GLenum type,int m,uint32_t col,float alpha){
    if(type!=GL_TRIANGLE_STRIP||n<3||n>128)return;
    float r=((col>>16)&255)/255.f,g=((col>>8)&255)/255.f,b=(col&255)/255.f;
    for(int i=0;i<n-2;i++){
        const float *p=xy+2*i;
        float ymin=minf(p[1],minf(p[3],p[5])),ymax=maxf(p[1],maxf(p[3],p[5]));
        int y0=(int)maxf(0,ceilf(ymin-.5f)),y1=(int)minf(FH,ceilf(ymax-.5f));
        for(int y=y0;y<y1;y++){
            float qy=y+.5f,xs[3];int count=0;
            for(int j=0;j<3;j++){int k=(j+1)%3;float a=p[2*j+1],z=p[2*k+1];if(qy>=minf(a,z)&&qy<maxf(a,z))xs[count++]=p[2*j]+(p[2*k]-p[2*j])*(qy-a)/(z-a);}
            if(count!=2)continue;
            int x0=(int)maxf(0,ceilf(minf(xs[0],xs[1])-.5f)),x1=(int)minf(FW,ceilf(maxf(xs[0],xs[1])-.5f));
            float rr=r,gg=g,bb=b,aa0=alpha;if(m==9){float k=sat((qy-200)/280);rr=mixf(.28f,.039f,k);gg=mixf(.51f,.11f,k);bb=mixf(.90f,.275f,k);aa0=mixf(.6f,.96f,k);}
            for(int x=x0;x<x1;x++)pixel(x,y,rr,gg,bb,aa0,0);
        }
    }
}
