/* Native GLES2 Cheyon view. Include after the existing HMI drawing helpers.
 * All GL operations on the existing Screen/EGL render thread. */
#ifndef CHEYON_UI_H
#define CHEYON_UI_H
#include <math.h>
#include <time.h>
#include <stdio.h>
#include <string.h>

#define CH_N 12288
static GLuint ch_program;
static GLint ch_point, ch_time, ch_amp, ch_pitch, ch_center, ch_pass, ch_scale;
static GLfloat ch_vertices[CH_N][3];
static int ch_attempted;
static double ch_last_read=-1, ch_epoch=-1;
static float ch_level, ch_hz, ch_target, ch_target_hz;
static char ch_mode[16]="idle";
static int ch_demo=0,ch_online=0;
static double ch_now(void){struct timespec t; if(clock_gettime(CLOCK_MONOTONIC,&t)) return 0; return t.tv_sec+t.tv_nsec*1e-9;}
static void ch_audio(double t){
    if(ch_last_read<0 || t-ch_last_read>=0.10){
        ch_last_read=t; ch_target=0; ch_target_hz=0; ch_online=0; strcpy(ch_mode,"idle");
        FILE *f=fopen("voice-runtime/voice.state","r");
        if(f){char magic[16],mode[16];double stamp;float rms,hz;
            if(fscanf(f,"%15s %lf %f %f %15s",magic,&stamp,&rms,&hz,mode)==5 &&
               !strcmp(magic,"CHEYON1") && isfinite(stamp)&&isfinite(rms)&&isfinite(hz)&&
               t-stamp>=-0.1&&t-stamp<0.65&&(!strcmp(mode,"listening")||!strcmp(mode,"speaking")||!strcmp(mode,"demo")||!strcmp(mode,"thinking")||!strcmp(mode,"idle")||!strcmp(mode,"ready")||!strcmp(mode,"error"))){
                ch_online=1;ch_target=(float)clamp(rms*5,0,1);ch_target_hz=(float)clamp(hz,0,450);strcpy(ch_mode,mode);
            } fclose(f);
        }
    }
    if(ch_demo && !strcmp(ch_mode,"idle")){
        ch_target=(float)(.16+.25*pow(.5+.5*sin(t*4),2));
        ch_target_hz=(float)(180+75*sin(t*1.8));
    }
    if(ch_online && !strcmp(ch_mode,"listening"))ch_target=.13f+.08f*(float)sin(t*4);
    if(ch_online && !strcmp(ch_mode,"thinking"))ch_target=.25f+.15f*(float)sin(t*6);
    ch_level+=.18f*(ch_target-ch_level); ch_hz+=.18f*(ch_target_hz-ch_hz);
}
static int ch_init(void){
    if(ch_attempted)return ch_program!=0;
    ch_attempted=1;
    const char *vs=
        "attribute vec3 p; uniform float t,amp,pitch,scale; uniform mediump float pass; uniform vec2 center; varying mediump vec4 v;"
        "void main(){float a=t*.22; float shell=length(p); vec3 n=p/shell;"
        "vec3 q=vec3(n.x*cos(a)+n.z*sin(a),n.y,-n.x*sin(a)+n.z*cos(a));"
        "float tilt=.24; q=vec3(q.x,q.y*cos(tilt)-q.z*sin(tilt),q.y*sin(tilt)+q.z*cos(tilt));"
        "float phase=t*(1.5+pitch*5.0); float f=sin(q.x*12.0+q.y*9.0+phase+2.0*sin(q.z*5.0-t*.6));"
        "float g=sin(q.y*19.0-q.z*8.0-phase*.65);"
        "float r=shell*(1.0+.024*f+.018*g+amp*(.07+.055*f+.025*g)); vec3 d=q*r;"
        "float perspective=1.0/(1.0-.14*d.z);"
        "gl_Position=vec4(center+vec2(d.x*.180,d.y*.3072)*perspective,0.,1.);"
        "float edge=pow(max(0.0,1.0-abs(q.z)),1.6); float k=clamp((q.y+1.0)*.5,0.,1.);"
        "vec3 c=mix(vec3(1.,.18,.42),vec3(.37,.32,1.),smoothstep(.18,.72,k));"
        "c=mix(c,vec3(.12,.82,1.),smoothstep(.64,1.,k));"
        "c=mix(c,vec3(1.,.56,.12),1.-smoothstep(.02,.28,k));"
        "float bands=.68+.32*smoothstep(-.65,.85,f*.7+g*.3);"
        "float front=smoothstep(-.75,.85,q.z); float surface=smoothstep(.65,1.0,shell);"
        "float light=.43+.34*front+.23*edge;"
        "c=mix(c,vec3(.9,.94,1.),.22*pow(max(0.0,dot(q,normalize(vec3(-.4,.6,1.)))),5.0));"
        "float alpha=(.23+.30*front+.30*edge)*(.50+.50*surface)*bands;"
        "v=vec4(c*light,alpha*(pass>.5?.14:1.0));"
        "gl_PointSize=scale*(pass>.5?8.0+4.0*edge:2.3+1.6*edge+.6*front+amp*.9); }";
    const char *fs="precision mediump float; uniform mediump float pass; varying mediump vec4 v; void main(){float d=length(gl_PointCoord-vec2(.5));float fall=pass>.5?pow(max(0.0,1.0-2.0*d),2.5):1.0-smoothstep(.19,.5,d);gl_FragColor=vec4(v.rgb,v.a*fall);}";
    GLuint a=shader(GL_VERTEX_SHADER,vs), b=shader(GL_FRAGMENT_SHADER,fs);
    if(!a||!b){if(a)glDeleteShader(a);if(b)glDeleteShader(b);return 0;}
    GLuint p=glCreateProgram();if(!p){glDeleteShader(a);glDeleteShader(b);return 0;}
    glAttachShader(p,a);glAttachShader(p,b);glLinkProgram(p);glDeleteShader(a);glDeleteShader(b);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return 0;}
    ch_point=glGetAttribLocation(p,"p");ch_time=glGetUniformLocation(p,"t");ch_amp=glGetUniformLocation(p,"amp");ch_pitch=glGetUniformLocation(p,"pitch");ch_center=glGetUniformLocation(p,"center");
    ch_pass=glGetUniformLocation(p,"pass");ch_scale=glGetUniformLocation(p,"scale");
    if(ch_point<0){glDeleteProgram(p);return 0;}ch_program=p;
    /* Three interleaved spherical shells: bright skin plus volumetric depth. */
    for(int i=0;i<CH_N;i++){
        int j=i%4096,layer=i/4096;
        double y=1.-2.*(j+.5)/4096, a=j*2.399963229728653+layer*1.7;
        double r=sqrt(1.-y*y), shell=layer==0?1.0:layer==1?.96:.70+.21*(.5+.5*sin(j*1.6180339));
        ch_vertices[i][0]=(float)(shell*r*cos(a));ch_vertices[i][1]=(float)(shell*y);ch_vertices[i][2]=(float)(shell*r*sin(a));
    }
    return 1;
}
static void ch_orb(float x,float y,double t){
    if(!ch_init()){arc(x,y,85,360,3,PURPLE);arc(x,y,72,240,2,CYAN);return;}
    GLint oldbuf=0;glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldbuf);
    glBindBuffer(GL_ARRAY_BUFFER,0);glUseProgram(ch_program);
    glDisableVertexAttribArray((GLuint)a_pos);glDisableVertexAttribArray((GLuint)a_uv);
    glEnableVertexAttribArray((GLuint)ch_point);
    glVertexAttribPointer((GLuint)ch_point,3,GL_FLOAT,GL_FALSE,0,ch_vertices);
    glUniform1f(ch_time,(float)t);glUniform1f(ch_amp,ch_level);glUniform1f(ch_pitch,ch_hz/450.f);
    glUniform2f(ch_center,x*2/W-1,1-y*2/H);
    GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
    glUniform1f(ch_scale,fminf(viewport[2]/W,viewport[3]/H));
    /* Broad soft bloom, then defined luminous cores. Restore the HMI blend. */
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);glUniform1f(ch_pass,1.f);
    glDrawArrays(GL_POINTS,0,CH_N);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glUniform1f(ch_pass,0.f);
    glDrawArrays(GL_POINTS,0,CH_N);
    glDisableVertexAttribArray((GLuint)ch_point);glUseProgram(prog);
    glEnableVertexAttribArray((GLuint)a_pos);glEnableVertexAttribArray((GLuint)a_uv);
    glBindBuffer(GL_ARRAY_BUFFER,(GLuint)oldbuf);
}

#endif
