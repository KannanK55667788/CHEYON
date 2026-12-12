#ifndef CHEYON_SOUND_SETTINGS_H
#define CHEYON_SOUND_SETTINGS_H
/* Included after volume[] and voice_enabled. Single writer: render thread. */
static int sound_save(void){
    FILE *f=fopen("voice-runtime/sound.settings.new","w");
    if(!f){sound_save_error=1;return 0;}
    int ok=fprintf(f,"CHEYON-SOUND1 %d %d %d %d %d\n",volume[0],volume[1],volume[2],volume[3],voice_enabled)>0;
    if(fclose(f)!=0)ok=0;
    if(ok&&rename("voice-runtime/sound.settings.new","voice-runtime/sound.settings")==0){sound_save_error=0;return 1;}
    sound_save_error=1;return 0;
}
static void sound_load(void){
    if(sound_loaded)return;
    sound_loaded=1;
    FILE *f=fopen("voice-runtime/sound.settings","r");int v[4],e;char magic[32];int ok=0;
    if(f){ok=fscanf(f,"%31s %d %d %d %d %d",magic,&v[0],&v[1],&v[2],&v[3],&e)==6;fclose(f);}
    if(ok&&!strcmp(magic,"CHEYON-SOUND1")&&(e==0||e==1)&&v[0]>=0&&v[0]<=100&&v[1]>=0&&v[1]<=100&&v[2]>=0&&v[2]<=100&&v[3]>=0&&v[3]<=100){for(int i=0;i<4;i++)volume[i]=v[i];voice_enabled=e;}
    else sound_save();
}
#endif
