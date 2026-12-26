"""Live X11 fixture-library folder, searchable Setup catalog and preserved reserved span.
All XML is synthetic and the real native program runs without lighting output.
"""
import argparse
import pathlib
import shlex
import shutil
from live_x11_driver import Desk

parser = argparse.ArgumentParser()
parser.add_argument("binary", type=pathlib.Path)
parser.add_argument("xvfb", type=pathlib.Path)
parser.add_argument("output", type=pathlib.Path)
parser.add_argument("--tcp-loopback", action="store_true")
parser.add_argument("--arch-root", type=pathlib.Path, help="optional isolated Arch userland for audit")
parser.add_argument("--arch-x11", type=pathlib.Path, help="optional separately verified Arch X11 runtime tree")
args = parser.parse_args()
root = args.output.resolve()
portable = root.with_name(root.name + "-portable")
(portable / "bin").mkdir(parents=True, exist_ok=False)
fixture_dir = portable / "fixtures" / "Synthetic Manufacturer"
fixture_dir.mkdir(parents=True)
exe = portable / "bin" / "gma2-port"
shutil.copy2(args.binary.resolve(), exe)
(fixture_dir / "synthetic.xml").write_text('''<MA><FixtureType name="Synthetic Eight" mode="safe">
<manufacturer>Test Rig</manufacturer><Modules><Module index="0">
<ChannelType attribute="DIM" coarse="1"/><ChannelType attribute="PAN" coarse="7" fine="2" feature="POSITION" preset="POSITION">
<ChannelFunction index="0" from="-270" to="270" physfrom="-1.5" physto="1.5" min_dmx_24="0" max_dmx_24="16777215" subattribute="PAN"><ChannelSet index="0" name="Home" from_dmx="32768" to_dmx="32768"/>''' + ''.join(f'<ChannelSet index="{i}" name="Position {i}" from_dmx="{i}" to_dmx="{i}"/>' for i in range(1, 41)) + '''</ChannelFunction>
</ChannelType>
<ChannelType attribute="CUSTOM1" coarse="4"/></Module></Modules>
<Instances><Instance index="0" module_index="0"/></Instances></FixtureType></MA>''')
(fixture_dir / "instance.xml").write_text('<MA><Fixture><FixtureType name="not a profile"/></Fixture></MA>')
if args.arch_root or args.arch_x11:
    assert args.arch_root and args.arch_x11
    # The userland already has the real Arch loader, glibc, C++ and Expat. Bind
    # only verified X11 libraries, executable/fixtures and this synthetic output folder.
    q = shlex.quote
    wrapper = portable / "run-in-arch"
    wrapper.write_text(f'''#!/bin/sh
exec bwrap --die-with-parent --unshare-user --uid 0 --gid 0 --ro-bind {q(str(args.arch_root.resolve()))} / --dev /dev --proc /proc --tmpfs /tmp --ro-bind {q(str(args.arch_x11.resolve()))} /mnt --ro-bind {q(str(portable))} /opt --bind "$PWD" /root --chdir /root --setenv HOME /root --setenv XAUTHORITY /root/auth --setenv XDG_CONFIG_HOME /root/config --setenv XDG_DATA_HOME /root/data --setenv LD_LIBRARY_PATH /mnt/usr/lib -- /opt/bin/gma2-port "$@"
''')
    wrapper.chmod(0o700)
    exe = wrapper

desk = Desk(exe, args.xvfb, root, number=181, tcp_loopback=args.tcp_loopback)


def click(x, y, needle):
    # Do not repeat a pointer action on a newly closed modal. The first
    # click must produce its own response before the next visible control.
    return desk.click_wait(x, y, needle)


def select_synthetic():
    click(300,285, "Type to filter by manufacturer")
    desk.type("Synthetic")
    desk.key("Return")
    desk.grab("fixture_catalog_filtered")
    click(240,322, "verify physical Footprint")
    desk.wait_log('XML:TEST%20RIG|SYNTHETIC%20EIGHT|SAFE')


try:
    desk.wait_log('fixture-library: 1 profile(s) added')
    desk.wait_log('Fixture instance export, not FixtureType')
    click(1003, 34, "console: Setup -> Setup")
    click(98,338, "Patch & Fixture Schedule")
    click(211,285, "Fixture Types: select a profile")
    click(300,285, "Type to filter by manufacturer")
    desk.type("Synthetic")
    desk.key("Return")
    click(240,322, "Fixture profile detail (read only)")
    desk.grab("fixture_profile_detail")
    # Row zero starts below the measured taller Setup header. Wheel down
    # once exposes ID as first row; paged sets remain distinct and navigable.
    desk.click(240,322, button=5)
    click(240,322, "ID: XML:TEST%20RIG|SYNTHETIC%20EIGHT|SAFE")
    desk.click(240,322, button=4)
    click(240,418, "Slot: pan | coarse offset 6 | fine offset 1")
    for _ in range(6):
        desk.click(240,322, button=5)
    click(240,450, "Set #0 | DMX raw 32768 .. 32768 | Home")
    desk.grab("fixture_profile_channel_functions")
    desk.click(738,285) # next page: 12 visible catalog rows after new Setup header
    click(240,322, "Set #4 | DMX raw 4 .. 4 | Position 4")
    desk.click(240,322, button=5)
    click(240,322, "Set #5 | DMX raw 5 .. 5 | Position 5")
    desk.click(240,322, button=4) # return to same page before Prev
    desk.click(708,285)
    click(240,322, "Slot: pan | coarse offset 6 | fine offset 1")
    click(65,285, "Fixture Types")
    click(240,322, "Fixture profile detail (read only)") # filter preserved
    click(65,285, "Fixture Types")
    click(65,285, "Patch Schedule")
    click(77,285, "Add Fixture: choose a supported fixture type")
    select_synthetic()
    desk.grab("new_fixture_prefilled")
    click(1040, 570, "-> ok=1 Patched fixture")
    desk.cmd("Patch Fixture 1 At Universe 1 Address 1 Footprint 8", please=(1040, 570))
    # Re-select its same profile from the Type column. The manual reserved extra
    # channel must survive, rather than silently shrinking the physical footprint.
    click(330,319, "Choose a supported replacement fixture type")
    click(300,285, "Type to filter by manufacturer")
    desk.type("Synthetic")
    desk.key("Return")
    start = len(desk.logs())
    click(240,322, "reserved DMX channels")
    desk.wait_log("Footprint 8", start=start)
    desk.grab("retained_footprint_prefilled")
    click(1040, 570, "-> ok=1 Patched fixture")
    click(723,253, "Setup closed")
    desk.cmd("fixture 1 at 50", please=(1040, 570))
    desk.cmd("fixture 1 at custom1 25", please=(1040, 570))
    # Actual imported ChannelSet Home is selected through the visible Pan encoder
    # calculator, not an invented gobo name nor a typed numeric command.
    desk.click(172,21)
    click(128,180,"attribute-calculator: opened Pan named=41")
    desk.grab("named_attribute_calculator")
    click(318,328,"Set Home on 1 fixture(s)")
    desk.cmd("store cue 1", please=(1040, 570))
    click(1054, 34, "backup: opened")
    desk.backup_menu("save")
    click(981, 610, "backup: save ok=1")
    saved = (desk.root / "Untitled.show").read_text()
    assert 'patch 1 universe=1 address=1 footprint=8' in saved, saved
    assert 'fprofile "XML:TEST%20RIG|SYNTHETIC%20EIGHT|SAFE"' in saved
    assert 'fslot "XML:TEST%20RIG|SYNTHETIC%20EIGHT|SAFE" "pan" 6 1 1' in saved
    assert 'a 1 custom1 25' in saved
    import re
    match=re.search(r'^a 1 pan ([-+0-9.eE]+)$',saved,re.M)
    assert match and abs(float(match.group(1))-32768*100/65535)<1e-8, saved
    desk.grab("backup_saved_imported_type")
    print("ok: folder beside bin -> XML catalog filtered -> real patch -> same type retains reserved footprint -> generic attribute -> actual named ChannelSet -> Backup Save", flush=True)
finally:
    desk.close()
