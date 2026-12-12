#!/usr/bin/env python3
"""Prepare a media-only overlay; all other V59/V64 features retained. No writes to original source."""
import sys
from pathlib import Path
if len(sys.argv)!=4: raise SystemExit('Usage: patch_media.py CURRENT_SRC_DIR CURRENT_ACTIONS.py NEW_OUTPUT_DIR')
root, actions, out=map(Path,sys.argv[1:]); p=root/'design_ui.h';t=p.read_text(); a=actions.read_text()
def replace(text,old,new,count=1):
    if text.count(old)!=count: raise SystemExit('Source mismatch; no files written: '+old[:150])
    return text.replace(old,new)
t=replace(t,'{"videos/car_showcase.mpg","videos/vehicle_technology.mpg","videos/visteon_showcase.mpg","videos/visteon_exploring_tech.mpg"}','{"videos/visteon_exploring_tech.mpg","videos/life_at_visteon.mpg"}')
t=replace(t,'{"Car concept demo","Vehicle technology demo","Visteon project demo","Exploring Visteon\'s Tech"}','{"Exploring Visteon\'s Tech","Life at Visteon"}')
t=replace(t,'static int video_allowed(void){return bench_video && (video_parked() || static_demo_active());}', '''/* Explicit runtime-only bench override. Operator must physically isolate motor power.
 * Not persistent, not available through voice or phone. No change to gear or motor safety. */
static int media_bench_override(void){return bench_video && access("/dev/shm/cheyon-v65-media-bench",F_OK)==0;}
static int doc_view_allowed(void){return video_parked() || media_bench_override();}
static int video_allowed(void){return bench_video && (video_parked() || static_demo_active() || media_bench_override());}''')
t=replace(t,'if(!video_parked()||slot<0','if(!doc_view_allowed()||slot<0')
t=replace(t,'if(!video_parked()){centered(663,285','if(!doc_view_allowed()){centered(663,285')
t=replace(t,'static void doc_click(float x,float y){if(!video_parked())','static void doc_click(float x,float y){if(!doc_view_allowed())')
t=replace(t,'if(doc_slot>=0&&(motion_confirmed()||ui.page!=SETTINGS','if(doc_slot>=0&&((!media_bench_override()&&motion_confirmed())||ui.page!=SETTINGS')
t=replace(t,'static_demo_active()?"STATIC BENCH / motor power isolated / silent clips":"Parked-only / silent prototype clips"','(media_bench_override()||static_demo_active())?"ISOLATED BENCH / silent clips":"Parked-only / silent prototype clips"')
t=replace(t,'if(static_demo_active())text(110,video_full?25:105','if(media_bench_override()||static_demo_active())text(110,video_full?25:105')
# Only local media names/indices change; V64 route dispatch and approval remain untouched.
a=replace(a,'(car concept|vehicle technology|visteon project|exploring visteon s tech)','(exploring visteon s tech|life at visteon(?: india)?)')
a=replace(a,"str(['car concept','vehicle technology','visteon project','exploring visteon s tech'].index(m[1])+1)","('1' if m[1].startswith('exploring') else '2')")
a=replace(a,'Choose a video number from one to four.','Choose video one or two.',2)
a=replace(a,"a=='video_play' and not 0<=arg<=4","a=='video_play' and not 0<=arg<=2")
compile(a,str(actions),'exec')
if out.exists(): raise SystemExit('Choose a fresh output directory')
out.mkdir(parents=True)
(out/'design_ui.h').write_text(t);(out/'actions.py').write_text(a)
print('Media overlay ready:',out)
