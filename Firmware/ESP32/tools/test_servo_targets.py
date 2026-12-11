"""Check the actual ESP32 trajectory sampler, native units, playback and stop."""
import json, math, pathlib, sys, time
import serial
root=pathlib.Path(__file__).resolve().parents[1]
reference=json.loads((root/'tools/preset_reference.json').read_text())
cal=json.loads((root/'servo_calibration.json').read_text())['joints']
rig=json.loads((root.parent/'VirtualBrains/rig.json').read_text())['joints']
s=serial.Serial(port=None,baudrate=115200,timeout=.05)
s.dtr=False;s.rts=False;s.port=sys.argv[1] if len(sys.argv)>1 else 'COM4'
s.open();checks=[]
def request(command,end=None):
    s.write((command+'\n').encode());s.flush()
    data=b'';deadline=time.monotonic()+3
    while time.monotonic()<deadline:
        data+=s.read(max(1,s.in_waiting))
        text=data.decode(errors='replace').replace('\r','')
        if end and end+'\n' in text:return text
        if not end and data.endswith(b'\n'):return text
    raise AssertionError('Reply timeout: '+command+' '+repr(data))
def fields(line):return dict(item.split('=',1) for item in line.split()[1:] if '=' in item)
def rows(reply):return [fields(line) for line in reply.splitlines() if line.startswith('SERVO ')]
try:
    s.write(b'\n');time.sleep(.1);s.reset_input_buffer()
    assert 'mode=dry_run servo_outputs=disabled' in request('status')
    for case in reference['cases']:
        line=case['line'];got=rows(request(line,'END sample'));assert len(got)==20
        for j,(row,m,limit) in enumerate(zip(got,cal,rig)):
            expected=max(limit['min'],min(limit['max'],case['angles'][j]))
            assert row['joint']==reference['joints'][j]
            assert abs(float(row['deg'])-expected)<.025,(line,row,expected)
            native=max(m['output_min'],min(m['output_max'],m['center']+m['direction']*m['units_per_degree']*expected))
            assert abs(int(row['target'])-native)<=.55,(line,row,native)
            assert int(row['address'])==m['address'] and row['calibrated']=='0'
            if m['type']=='pca9685':assert abs(int(row['ticks50'])-int(row['target'])*4096/20000)<=.51
        checks.append(line)
    for option in ['seed=65536','v=101','v=-1','speed=49','speed=151','gaze=-11','gaze=11','seed=2 seed=3','v=4x']:
        assert request('nervous 2 '+option).startswith('ERR'),option
    request('nervous 1 seed=123 v=70');time.sleep(.4)
    before=fields(request('targets','END targets').splitlines()[0])
    request('nervous 3 seed=123 v=70')
    after=fields(request('targets','END targets').splitlines()[0])
    assert int(after['elapsed_ms'])>=int(before['elapsed_ms']),'Intensity change reset motion clock'
    request('nod 3 seed=123 v=70 speed=150');time.sleep(3)
    idle=fields(request('targets','END targets').splitlines()[0])
    assert idle['motion']=='idle' and idle['active']=='1','Gesture failed to return to idle'
    for command in ['sample wave 0 20','sample wave 2 -1','sample wave 2 60001','sample wave 2 2x','sample nervous 2 30 left','targets extra']:
        assert request(command).startswith('ERR'),command
    request('nervous 3');time.sleep(.3)
    first=request('targets','END targets');a=fields(first.splitlines()[0])
    time.sleep(.3);second=request('targets','END targets');b=fields(second.splitlines()[0])
    assert int(b['frames'])>int(a['frames']) and int(b['elapsed_ms'])>int(a['elapsed_ms'])
    request('stop');stopped=request('targets','END targets');time.sleep(.2)
    assert request('targets','END targets')==stopped,'Stop did not freeze target state'
    # A pose change is blended from the previous target, not reset to CAD zero.
    previous=rows(stopped);request('wave 3 left');new=request('targets','END targets');current=rows(new)
    for old,row,m in zip(previous,current,cal):assert abs(float(old['deg'])-float(row['deg']))<m['max_speed_deg_s']*.3+.05
    request('neutral 3');time.sleep(3)
    done=request('targets','END targets');assert fields(done.splitlines()[0])['active']=='0'
    assert all(abs(float(x['deg'])-float(y['deg']))<.02 for x,y in zip(rows(done),rows(request('sample neutral 3 0','END sample'))))
    report={'samples_passed':len(checks),'joint_comparisons':20*len(checks),'playback_advanced':True,'stop_froze_targets':True,'neutral_completed':True,'samples':checks}
    (root/'servo-target-test-results.json').write_text(json.dumps(report,indent=2))
    print('PASS:',len(checks),'samples /',20*len(checks),'joint comparisons; scheduling, stop, blending and completion.')
finally:
    s.write(b'stop\n');s.close()
