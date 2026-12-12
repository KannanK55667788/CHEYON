from PIL import Image, ImageDraw, ImageFont
import math, subprocess, pathlib
root=pathlib.Path(__file__).resolve().parent.parent/'videos';root.mkdir(exist_ok=True)
W,H=640,360
font='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
F=lambda n:ImageFont.truetype(font,n)
for index,(name,title,sub) in enumerate([
 ('car_showcase','CAR SHOWCASE','Original animated vehicle concept'),
 ('vehicle_technology','VEHICLE TECHNOLOGY','Wheel sensing / live telemetry'),
 ('visteon_showcase','VISTEON PROJECT PROTOTYPE','Student-made demo / not official company footage')]):
    cmd=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','640x360','-r','25','-i','-','-an','-c:v','mpeg1video','-b:v','700k','-pix_fmt','yuv420p','-f','mpeg',str(root/(name+'.mpg'))]
    p=subprocess.Popen(cmd,stdin=subprocess.PIPE)
    for i in range(150):
        t=i/25;im=Image.new('RGB',(W,H),(10,20,36));d=ImageDraw.Draw(im)
        for y in range(82,310,24):d.line((24,y,616,y),fill=(21,37,58))
        for x in range(24,617,32):d.line((x,82,x,310),fill=(21,37,58))
        d.text((24,19),title,font=F(23),fill=(235,245,255));d.text((24,51),sub,font=F(13),fill=(136,177,211))
        if index==0:
            cx=320+int(50*math.sin(t));d.line((20,270,620,270),fill=(98,130,155),width=3)
            for j in range(8):x=int((j*90-t*70)%720)-40;d.line((x,294,x+44,294),fill=(80,170,240),width=4)
            d.polygon([(cx-175,236),(cx-158,198),(cx-85,180),(cx-41,143),(cx+55,143),(cx+110,178),(cx+156,187),(cx+176,230),(cx+145,243),(cx-147,243)],fill=(29,115,190),outline=(124,213,255),width=3)
            d.polygon([(cx-68,179),(cx-32,151),(cx+46,151),(cx+88,179)],fill=(12,35,58))
            for x in (cx-108,cx+107):
                d.ellipse((x-30,220,x+30,280),fill=(8,12,19),outline=(124,213,255),width=3);d.ellipse((x-16,234,x+16,266),fill=(58,78,98));
                for k in range(5):a=t*5+k*math.tau/5;d.line((x,250,x+15*math.cos(a),250+15*math.sin(a)),fill=(185,211,230),width=2)
        elif index==1:
            for k,(x,label) in enumerate([(42,'HALL SENSOR'),(242,'QNX IPC'),(442,'CLUSTER')]):
                d.rounded_rectangle((x,127,x+156,234),12,fill=(20,48,76),outline=(76,189,241),width=2);d.text((x+12,144),label,font=F(15),fill=(225,240,255));
                if k<2:d.line((x+156,181,x+200,181),fill=(65,190,244),width=3)
                d.text((x+14,186),['PULSE','TELEMETRY',f'{int(18+18*math.sin(t)**2)} km/h'][k],font=F(16),fill=(108,220,237))
            x=40+int((t%2)/2*550);d.ellipse((x,252,x+10,262),fill=(106,229,175))
        else:
            for x,label,sub2 in [(48,'GALAXY','QNX / instrument cluster'),(334,'CHEYON','Debian / infotainment')]:
                d.rounded_rectangle((x,112,x+258,266),12,fill=(20,43,69),outline=(70,145,219),width=2);d.text((x+18,126),label,font=F(22),fill=(218,240,255));d.text((x+18,157),sub2,font=F(12),fill=(120,178,218))
                if x==48:d.arc((x+76,182,x+180,254),180,360,fill=(80,203,247),width=7);d.text((x+102,212),str(int(22+10*math.sin(t))),font=F(22),fill=(230,245,255))
                else:d.line([(x+22,236),(x+80,200),(x+120,220),(x+180,185),(x+230,205)],fill=(76,190,255),width=5)
        d.text((24,325),'BENCH DEMO  |  ORIGINAL GRAPHICS  |  SILENT',font=F(12),fill=(122,165,195));p.stdin.write(im.tobytes())
    p.stdin.close();assert p.wait()==0
