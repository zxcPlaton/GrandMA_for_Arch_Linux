"""Exercise the actual native product offscreen preview with authored stage placements.
Both scenes are synthetic, use actual Console/DMX state and no hardware output.
"""
import os, pathlib, struct, subprocess, sys, tempfile, zlib
EXE=pathlib.Path(sys.argv[1]).resolve()

def render(folder, name, show, commands):
    p=folder/name
    environment={**os.environ,'GMA2_OFFSCREEN_STAGE3D':'1','GMA2_OFFSCREEN_STAGE_RENDER_ONLY':'1',
                 'HOME':str(folder),'XDG_DATA_HOME':str(folder/'data'),'XDG_CONFIG_HOME':str(folder/'config')}
    result=subprocess.run([str(EXE),str(p),str(show),'',*commands],cwd=folder,env=environment,
                          capture_output=True,text=True,timeout=45)
    assert result.returncode==0 and 'ok=0' not in result.stdout, result.stdout+result.stderr
    return p.read_bytes()

def pixels(blob):
    assert blob[:8]==b'\x89PNG\r\n\x1a\n'
    i=8; chunks=[]
    while i<len(blob):
        n=struct.unpack_from('>I',blob,i)[0];t=blob[i+4:i+8];d=blob[i+8:i+8+n];i+=12+n
        if t==b'IHDR':
            w,h,depth,kind,*_=struct.unpack('>IIBBBBB',d);assert depth==8 and kind==2
        elif t==b'IDAT':chunks.append(d)
        elif t==b'IEND':break
    assert (w,h)==(1280,800)
    data=zlib.decompress(b''.join(chunks)); stride=1+3*w; assert len(data)==h*stride
    result=[]
    for y in range(h):
        row=data[y*stride:(y+1)*stride];assert row[0]==0
        result.append(row[1:])
    return b''.join(result)

def colored(data):
    red=blue=0
    for i in range(0,len(data),3):
        r,g,b=data[i:i+3]
        red+=r>g+20 and r>b+20
        blue+=b>r+20 and b>g+20
    return red,blue

with tempfile.TemporaryDirectory(prefix='gma2-stage-product-') as tmp:
    folder=pathlib.Path(tmp); show=folder/'stage.show'
    commands=['Patch Fixture 11 At Universe 1 Address 1 Type WASH',
              'Patch Fixture 22 At Universe 1 Address 6 Type WASH',
              'StagePosition Fixture 11 X -2.25 Y 0 Z 5.2 Yaw 30 Pitch 14',
              'StagePosition Fixture 22 X 2.25 Y 0 Z 5.2 Yaw -30 Pitch 14',
              'Fixture 11 At Full','Fixture 11 At Red Full','Fixture 22 At Full','Fixture 22 At Blue Full',
              'Store Cue 1','Clear','Clear','Clear','Go Cue 1',f'Save "{show}"']
    first=pixels(render(folder,'first.png','--new',commands))
    text=show.read_text()
    assert 'stageposition 11 -2.25 0 5.2 30 14' in text or 'stageposition 11 -2.25 0 5.2000000000000002 30 14' in text,text
    assert 'stageposition 22 2.25 0' in text,text
    dark=pixels(render(folder,'dark.png',show,[]))
    reopened=pixels(render(folder,'reopened.png',show,['Go Cue 1']))
    red,blue=colored(reopened); dark_red,dark_blue=colored(dark)
    assert red>dark_red+100 and blue>dark_blue+100,(red,blue,dark_red,dark_blue)
    assert first==reopened,'fresh process lost authored stage positions or actual light state'
    moved=pixels(render(folder,'moved.png',show,['Go Cue 1','StagePosition Fixture 11 X -3.25 Y 1 Z 4']))
    assert moved!=reopened
    print('Stage3D product entrypoint: real red and blue light, dark vs cue playback, exact fresh-process placement/render roundtrip and edit verified.')
