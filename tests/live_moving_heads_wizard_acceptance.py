"""Chapter 9 gapped Fixture/Channel IDs in a pre-programming Wizard transaction.
The profile is synthetic; mouse controls only (keyboard is used to type wizard input/file names).
"""
from live_x11_driver import Desk
import argparse,pathlib,re,shutil

p=argparse.ArgumentParser()
p.add_argument('binary',type=pathlib.Path);p.add_argument('xvfb',type=pathlib.Path)
p.add_argument('output',type=pathlib.Path);p.add_argument('--tcp-loopback',action='store_true')
a=p.parse_args()
root=a.output.resolve(); portable=root.with_name(root.name+'-portable')
(portable/'bin').mkdir(parents=True,exist_ok=False)
fixture_dir=portable/'fixtures';fixture_dir.mkdir()
exe=portable/'bin/gma2-port';shutil.copy2(a.binary.resolve(),exe)
# Last declared channel at 31 establishes the extended physical footprint. This is not a vendor profile.
(fixture_dir/'synthetic.xml').write_text('''<MA><FixtureType name="Synthetic 31" mode="Extended">
<manufacturer>Test Rig</manufacturer><Modules><Module index="0">
<ChannelType attribute="DIM" coarse="1"/><ChannelType attribute="PAN" coarse="2" fine="3"/>
<ChannelType attribute="TILT" coarse="4" fine="5"/><ChannelType attribute="COLORRGB1" coarse="6"/>
<ChannelType attribute="COLORRGB2" coarse="7"/><ChannelType attribute="COLORRGB3" coarse="8"/>
<ChannelType attribute="CUSTOM31" coarse="31"/></Module></Modules>
<Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>''')
s=Desk(exe,a.xvfb,root,number=198,tcp_loopback=a.tcp_loopback)
def field(row,value):
    s.click(448,240+45*row);s.type(str(value))
def open_catalog():
    s.click_wait(77,285,'Add Fixture: choose a supported fixture type')
    s.click_wait(300,285,'Type to filter by manufacturer')
    s.type('Test Rig');s.key('Return')
    s.click_wait(240,322,'verify physical Footprint')
def patches(text):return [line for line in text.splitlines() if line.startswith('patch ')]
try:
    s.wait_log('fixture-library: 1 profile(s) added')
    s.click_wait(1003,34,'console: Setup -> Setup')
    s.click_wait(98,338,'Patch & Fixture Schedule')
    # Create the conventional dimmer layer from chapter 02, then add a separate moving layer.
    s.click_wait(77,285,'Add Fixture: choose a supported fixture type')
    s.click_wait(240,322,'Review fixture number and address')
    field(1,'Dim 1');field(2,40);field(3,0);field(4,1)
    s.click_wait(495,589,'Patched fixture batch count=40')
    s.click_wait(41,505,'added Layer 2 (empty)')
    open_catalog()
    field(1,'Head 1');field(2,9)
    ids='111,112,113,121,122,123,131,132,133'
    field(3,ids);field(4,ids);field(5,'2.001');field(6,31)
    s.grab('explicit_id_wizard')
    s.click_wait(495,589,'Patched fixture batch count=9')
    s.grab('dual_ids_schedule')
    # Collision must leave all nine unchanged, including their physical addresses.
    open_catalog();field(2,2);field(3,'171,133');field(4,'171,133');field(5,'3.001');field(6,31)
    s.click_wait(495,589,'fixture-wizard: Apply -> ok=0')
    s.click(250,589)
    s.click_wait(723,253,'Setup closed')
    s.click_wait(1054,34,'backup: opened');s.backup_menu("save")
    s.click_wait(981,610,'backup: save ok=1')
    path=s.root/'Untitled.show';text=path.read_text();rows=patches(text)
    assert len(rows)==49,rows
    assert 'patch 40 universe=1 address=40 footprint=1' in rows[39]
    for n,id in enumerate(map(int,ids.split(','))):
        expected=f'patch {id} universe=2 address={1+n*31} footprint=31 fixture_id={id} channel_id={id} logical_channel=1'
        assert expected in rows[40+n],rows[40+n]
        assert f'Head {n+1}' in text
    assert 'fprofile "XML:TEST%20RIG|SYNTHETIC%2031|EXTENDED"' in text
    # Reload through actual Backup Load. The file list includes directories first.
    s.backup_menu("load")
    entries=sorted([p for p in s.root.iterdir() if p.is_dir() or p.name.endswith('.show')],key=lambda p:(not p.is_dir(),p.name))
    row=entries.index(path);assert row<7
    s.click(370,160+180+26*row+12)
    s.click(981,610);s.click_wait(966,610,'backup: load ok=1')
    s.backup_menu("save");s.type('Reloaded.show');s.click_wait(981,610,'backup: save ok=1')
    assert patches((s.root/'Reloaded.show').read_text())==rows
    s.grab('reloaded_backup')
    print('ok: real mouse Wizard nine gapped dual IDs, 31-slot U2 addresses, collision rollback and Backup save/load/save',flush=True)
finally:s.close()
