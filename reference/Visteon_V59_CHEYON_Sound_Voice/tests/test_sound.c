#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
static int volume[4]={65,75,50,80},voice_enabled=1,sound_loaded=0,sound_save_error=0;
#include "../cheyon/src/sound_settings.h"
int main(void){
  mkdir("voice-runtime",0700);sound_load();assert(sound_save_error==0);
  volume[0]=23;volume[3]=0;voice_enabled=0;assert(sound_save());
  volume[0]=65;volume[3]=80;voice_enabled=1;sound_loaded=0;sound_load();
  assert(volume[0]==23&&volume[3]==0&&!voice_enabled);
  puts("PASS: sound settings save and reload");
}
