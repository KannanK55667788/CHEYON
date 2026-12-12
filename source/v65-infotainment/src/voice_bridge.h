#ifndef CHEYON_VOICE_BRIDGE_H
#define CHEYON_VOICE_BRIDGE_H
/* Same-user local file IPC; no shell, no vehicle actuator commands. */
static void voice_field(FILE *f,const char *key,const char *value){fprintf(f,"%s=",key);for(unsigned i=0;value[i]&&i<120;i++){unsigned char c=value[i];if(c>=32&&c<127)fputc(c,f);}fputc('\n',f);}
static void voice_bridge_tick(void){
    static double last=-100;static unsigned old_id;double t=cv_now();if(t-last<.2)return;last=t;
    FILE *f=fopen("voice-runtime/vehicle.state.new","w");if(f){
        fprintf(f,"stamp=%.6f\nparked=%d\nconnected=%d\nvideo_allowed=%d\nstatic_demo=%d\npage=%d\nvideo_playing=%d\n",t,video_parked(),cp_connected(),video_allowed(),static_demo_active(),ui.page,ui.video&&ui.page==VIDEO);
        if(cv_dmask&DG_RPM)fprintf(f,"speed=%.2f\nrpm=%u\n",dg_speed(cv_digital.rpm),cv_digital.rpm);else fputs("speed=--\nrpm=--\n",f);
        if(cv_dmask&DG_GEAR)fprintf(f,"gear=%c\n","PRND"[cv_digital.gear]);else fputs("gear=--\n",f);
        if(cv_amask&VT_ADC0)fprintf(f,"battery=%u\n",(cv_analog.adc0*100+127)/255);else fputs("battery=--\n",f);
        if(cv_amask&VT_FUEL)fprintf(f,"fuel=%u\n",(cv_analog.fuel*100+127)/255);else fputs("fuel=--\n",f);
        if(cv_amask&VT_BUS)fprintf(f,"voltage=%.3f\n",cv_analog.mv/1000.0);else fputs("voltage=--\n",f);
        if(cv_amask&VT_CUR)fprintf(f,"current=%d\n",cv_analog.ma);else fputs("current=--\n",f);
        if(cp_weather())fprintf(f,"temperature=%.1f\n",cp_temp10/10.);else fputs("temperature=--\n",f);
        if(vn_fresh()&&vn_data.state==1)fprintf(f,"eta=%u\n",(unsigned)vn_data.eta);else fputs("eta=--\n",f);
        voice_field(f,"road",cp_string(CP_ROAD));voice_field(f,"title",cp_music()?cp_string(CP_TITLE):"");
        if(fclose(f)==0)rename("voice-runtime/vehicle.state.new","voice-runtime/vehicle.state");
    }
    f=fopen("voice-runtime/request","r");if(!f)return;unsigned id;double stamp;char op[24];int arg;int n=fscanf(f,"%u %lf %23s %d",&id,&stamp,op,&arg);fclose(f);
    if(n!=4||!id||id==old_id||!isfinite(stamp)||t-stamp<0||t-stamp>2)return;
    old_id=id;
    const char *reply="Unsupported command.";
    if(cc_reverse||cp_pending())reply="Finish the current vehicle prompt first.";
    else if(!strcmp(op,"page")&&(arg==HOME||arg==NAV||arg==MUSIC||arg==VIDEO||arg==CAMERA||arg==CHEYON||arg==SETTINGS)){choose_page(arg);reply="Screen opened.";}
    else if(!strcmp(op,"settings")&&arg>=0&&arg<=4){choose_page(SETTINGS);settings_tab=arg;doc_close();reply="Settings opened.";}
    else if(!strcmp(op,"video_stop")||!strcmp(op,"video_pause")){ui.video=0;video_acc=0;video_full=0;if(!strcmp(op,"video_stop")){video_selected=0;video_close();}reply="Video stopped or paused.";}
    else if(!strncmp(op,"video_",6)){
        if(!video_allowed())reply="Video is locked. Confirm Park and zero RPM, or use the physically isolated stationary bench mode.";
        else if(!strcmp(op,"video_full")){if(video_selected&&video_ready&&ui.page==VIDEO){video_full=!!arg;reply="Video display changed.";}else reply="Open a video first.";}
        else if(!strcmp(op,"video_restart")||!strcmp(op,"video_resume")){
            if(!video_selected)reply="Choose a video first.";
            else if(music_pid>0)reply="Stop local audio before video playback.";
            else {choose_page(VIDEO);if(!video_ready&&!video_open())reply="Video could not be decoded.";else {if(video_eof||!strcmp(op,"video_restart"))video_seek(0);ui.video=!video_eof;reply=ui.video?"Video playing.":"Video could not restart.";}}
        }else if(!strcmp(op,"video_play")||!strcmp(op,"video_next")||!strcmp(op,"video_previous")){
            int total=sizeof(clip_files)/sizeof(clip_files[0]),idx=-1,old=-1;
            for(int i=0;i<total;i++)if(video_selected&&video_path&&!strcmp(video_path,clip_files[i]))old=i;
            if(!strcmp(op,"video_play")&&arg>=1&&arg<=total)idx=arg-1;
            else if(!strcmp(op,"video_play")&&arg==0){for(int i=0;i<total;i++)if(access(clip_files[i],R_OK)==0){idx=i;break;}}
            else if(!strcmp(op,"video_next")||!strcmp(op,"video_previous")){int step=!strcmp(op,"video_next")?1:-1;for(int i=1;i<=total;i++){int j=(old+step*i+total*2)%total;if(access(clip_files[j],R_OK)==0){idx=j;break;}}}
            if(idx<0||access(clip_files[idx],R_OK)!=0)reply="Requested video file is unavailable.";
            else if(music_pid>0)reply="Stop local audio before video playback.";
            else {choose_page(VIDEO);video_close();video_path=clip_files[idx];video_selected=1;video_attempted=0;if(video_open()){ui.video=1;reply="Video playing.";}else{video_selected=0;reply="Video could not be decoded.";}}
        }
    }
    else if(!strcmp(op,"theme")&&(arg==0||arg==1)){ui.day=arg;reply="Theme changed.";}
    else if(!strcmp(op,"brightness")&&arg>=10&&arg<=100){brightness=arg;reply="Display brightness preference changed.";}
    else if(!strcmp(op,"volume")||!strcmp(op,"volume_up")||!strcmp(op,"volume_down")||!strcmp(op,"mute")||!strcmp(op,"unmute")){
        static int before_mute=80;int v=volume[3];
        if(!strcmp(op,"volume"))v=arg;else if(!strcmp(op,"volume_up"))v+=10;else if(!strcmp(op,"volume_down"))v-=10;else if(!strcmp(op,"mute")){if(v>0)before_mute=v;v=0;}else v=before_mute;
        volume[3]=(int)clamp(v,0,100);reply=sound_save()?"CHEYON speech volume preference saved.":"Sound settings could not be saved.";
    }
    else if(!strcmp(op,"previous")||!strcmp(op,"next")||!strcmp(op,"play")||!strcmp(op,"pause")||!strcmp(op,"cancelnav")){
        if(!cp_connected())reply="Connect and approve HARALD first.";
        else if(!strcmp(op,"cancelnav")){cp_media_command(6);reply="Navigation cancellation requested.";}
        else if(!strcmp(op,"play")&&!cp_music())reply="Choose a track on HARALD first.";
        else {unsigned cmd=!strcmp(op,"previous")?1:!strcmp(op,"next")?3:!strcmp(op,"play")?4:5;cp_media_command(cmd);reply="Phone music command requested.";}
    }
    f=fopen("voice-runtime/reply.new","w");if(f){fprintf(f,"%u %s\n",id,reply);if(fclose(f)==0)rename("voice-runtime/reply.new","voice-runtime/reply");}
}
#endif
