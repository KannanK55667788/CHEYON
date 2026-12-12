import pathlib,sys,tempfile,os,time
with tempfile.TemporaryDirectory() as d:
    os.environ['CHEYON_RUNTIME']=d
    sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'voice'))
    import actions as a
    cases={
        'What is my current battery percentage?':('get_battery',None),
        'Tell me the speed of my car':('get_speed',None),
        'What is battery voltage?':('get_voltage',None),
        'What is my RPM?':('get_rpm',None),
        'Which gear am I in?':('get_gear',None),
        'What gear am I in?':('get_gear',None),
        'Open videos and play any video':('video_play','0'),
        'Go to videos and play any video':('video_play','0'),
        'Play video number two':('video_play','2'),
        'Resume video':('video_resume',None),
        'Pause the video':('video_pause',None),
        'Go to videos':('open_screen','videos'),
        'Play it another time':None,
        'Set motor speed to 100':None,
        'Open documents':('open_screen','documents'),
        'Switch to dark mode':('set_theme','dark'),
        'Play song hello':('media_play','hello'),
    }
    for text,expect in cases.items():
        intent=a.dispatch_text(text)
        actual=(intent['action'],intent.get('value')) if intent else None
        assert actual==expect,(text,actual,expect)
    a.atomic(a.ROOT/'vehicle.state',f'stamp={time.monotonic()}\nbattery=78\nspeed=--\nparked=0\nconnected=1\n')
    assert a.execute_action({'action':'get_battery'}).startswith('78 percent')
    assert 'unavailable' in a.execute_action({'action':'get_speed'})
    assert 'unavailable' in a.execute_action({'action':'get_voltage'})
    a.send=lambda op,arg=0:f'{op} {arg}'
    assert a.execute_action(a.dispatch_text('play any video'))=='video_play 0'
    assert a.execute_action(a.dispatch_text('open videos'))=='page 3'
    assert a.execute_action(a.dispatch_text('pause video'))=='video_pause 0'
    assert 'not available' in a.execute_action({'action':'motor_start'})
    assert a.execute_action({'action':'video_play','value':'9'}).startswith('Choose')
    print(f'PASS: {len(cases)} intent cases, fresh/missing telemetry, command routing, unsupported actuator rejection')
