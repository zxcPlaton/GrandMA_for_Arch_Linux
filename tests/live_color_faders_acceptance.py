"""Actual GUI Special Dialog faders on synthetic additive and subtractive fixtures."""
import argparse,pathlib,re,shutil,time
from live_x11_driver import Desk
p=argparse.ArgumentParser()
p.add_argument('binary',type=pathlib.Path);p.add_argument('xvfb',type=pathlib.Path)
p.add_argument('output',type=pathlib.Path);p.add_argument('--tcp-loopback',action='store_true')
a=p.parse_args()
portable=a.output.resolve().with_name(a.output.name+'-portable')
(portable/'bin').mkdir(parents=True,exist_ok=False)
(portable/'fixtures').mkdir()
exe=portable/'bin/gma2-port';shutil.copy2(a.binary,exe)
channels=''.join(f'<ChannelType attribute="COLORRGB{i}" coarse="{i+1}" feature="MIXCOLOR" preset="COLOR"><ChannelFunction index="0" physfrom="1" physto="0" min_dmx_24="0" max_dmx_24="16777215" subattribute="COLORRGB{i}"/></ChannelType>' for i in [1,2,3])
(portable/'fixtures/cmy.xml').write_text('<MA><FixtureType name="CMY" mode="Primary"><manufacturer>Synthetic</manufacturer><Modules><Module index="0"><ChannelType attribute="DIM" coarse="1"/>'+channels+'</Module></Modules><Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>')
s=Desk(exe,a.xvfb,a.output,number=191,tcp_loopback=a.tcp_loopback)
def drag(x,y0,y1):
    start=len(s.logs())
    s.xt.XTestFakeMotionEvent(s.d,0,x,y0,0)
    s.xt.XTestFakeButtonEvent(s.d,1,1,0);s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeMotionEvent(s.d,0,x,y1,0);s.x.XFlush(s.d);time.sleep(.12)
    s.xt.XTestFakeButtonEvent(s.d,1,0,0);s.x.XFlush(s.d)
    s.wait_log('color-picker: ok=1',start)
def opener():
    s.click_wait(1120,668,"color-picker: opened applicable=1")
try:
    s.wait_log("fixture-library: 1 profile(s) added")
    s.cmd("Patch Fixture 1 At Universe 1 Address 1 Type RGBW",please=(1030,560))
    start=len(s.logs())
    s.type('Patch Fixture 2 At Universe 1 Address 10 Type "XML:SYNTHETIC')
    s.key('bar',shift=True);s.type('CMY');s.key('bar',shift=True);s.type('PRIMARY"')
    s.click(1030,560,wait=.3)
    s.wait_log('Patched fixture 2',start)
    s.cmd("Fixture 1 + 2",please=(1030,560))
    s.click_wait(1230,478,"console: Screen 2")
    s.click_wait(540,632,"attribute tab 3")
    opener()
    s.numbered_menu(560,277,"color-picker: mode=Fader")
    s.numbered_menu(300,276,"color-picker: fader-space=RGB")
    s.grab("rgb_faders")
    s.numbered_menu(190,529,"color-picker: ok=1")
    drag(538,322,426)
    s.grab("rgb_mix")
    s.key("Escape")
    s.wing(True);s.cmd("Store Cue 1",please=(1030,560));s.wing(False)
    opener()
    before=len(s.logs())
    s.numbered_menu(430,276,"color-picker: fader-space=CMY")
    assert "color-picker: ok=1" not in s.logs()[before:], "switching display space changed the rig"
    s.numbered_menu(190,426,"color-picker: ok=1")
    s.grab("cmy_mix")
    s.key("Escape")
    s.wing(True);s.cmd("Store Cue 2",please=(1030,560));s.wing(False)
    opener()
    s.numbered_menu(180,276,"color-picker: fader-space=HSB")
    drag(665,322,426)
    s.grab("hsb_faders")
    s.numbered_menu(560,307,"color-picker: mode=HSB")
    s.grab("hsb_palette")
    s.key("Escape")
    s.wing(True);s.cmd("Store Cue 3",please=(1030,560));s.wing(False)
    s.wing(True);s.click_wait(1045,57,"backup: opened")
    s.click(921,307)
    s.click_wait(981,610,"backup: save ok=1")
    saved=(s.root/'Untitled.show').read_text()
    cues={}
    for line in saved.splitlines():
        bits=line.split()
        if bits[:1]==['cue']: cue=int(bits[2]);cues[cue]={}
        if bits[:1]==['a']:cues[cue][int(bits[1]),bits[2]]=float(bits[3])
    rgb1=[cues[1][1,'red'],cues[1][1,'green'],cues[1][1,'blue']]
    rgb2=[cues[2][1,'red'],cues[2][1,'green'],cues[2][1,'blue']]
    rgb3=[cues[3][1,'red'],cues[3][1,'green'],cues[3][1,'blue']]
    assert abs(rgb1[0])<1e-8 and 49<rgb1[1]<51 and abs(rgb1[2]-100)<1e-8,rgb1
    assert 49<rgb2[0]<51 and abs(rgb2[1]-rgb1[1])<1e-8 and abs(rgb2[2]-100)<1e-8,rgb2
    assert 49<rgb3[2]<51,rgb3
    for cue,rgb in [(1,rgb1),(2,rgb2),(3,rgb3)]:
        for i,v in enumerate(rgb,1):
            assert abs(cues[cue][2,f'colorrgb{i}']-(100-v))<1e-8,(cue,i,cues[cue],rgb)
        assert abs(cues[cue][1,'white'])<1e-8
    print("ok: actual RGB/CMY/HSB mouse fader clicks/drag; decoded saved cue levels and complementary subtractive mapping verified")
finally:s.close()
