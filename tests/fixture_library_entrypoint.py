"""Independent product-entrypoint test for a cold user fixture directory and portable show.
No vendor files or physical output. Synthetic profile has sparse/non-adjacent physical bytes.
"""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

OFFSCREEN = pathlib.Path(sys.argv[1]).resolve()
TYPE_ID = 'XML:TEST%20RIG|SYNTHETIC%20EIGHT|SAFE'
XML = '''<?xml version="1.0" encoding="UTF-8"?>
<MA xmlns="http://schemas.malighting.de/grandma2/xml/MA">
  <FixtureType name="Synthetic Eight" mode="safe">
    <manufacturer>Test Rig</manufacturer>
    <Modules><Module index="0">
      <ChannelType attribute="DIM" coarse="1"/>
      <ChannelType attribute="PAN" coarse="7" fine="2" default="32768" feature="POSITION" preset="POSITION">
        <ChannelFunction index="0" subattribute="PAN" attribute="PAN" min_dmx_24="0" max_dmx_24="16777215" from="-270" to="270" physfrom="-1" physto="1">
          <ChannelSet index="0" name="Home" from_dmx="32768" to_dmx="32768"/>
        </ChannelFunction>
      </ChannelType>
      <ChannelType attribute="CUSTOM1" coarse="4"/>
    </Module></Modules>
    <Instances><Instance index="0" module_index="0"/></Instances>
  </FixtureType>
</MA>
'''


def run(exe, args, cwd, env):
    p = subprocess.run([str(exe), *map(str, args)], cwd=cwd, env=env,
                       capture_output=True, text=True, timeout=30)
    if p.returncode != 0 or 'ok=0' in p.stdout:
        raise AssertionError(f'entrypoint failed: {p.returncode}\n{p.stdout}\n{p.stderr}')
    return p


with tempfile.TemporaryDirectory(prefix='gma2-fixture-entrypoint-') as tmp:
    d = pathlib.Path(tmp)
    app = d / 'portable'
    (app / 'bin').mkdir(parents=True)
    library = app / 'fixtures' / 'TestRig'
    library.mkdir(parents=True)
    exe = app / 'bin' / 'gma2-port-offscreen'
    shutil.copy2(OFFSCREEN, exe)
    (library / 'example.xml').write_text(XML, encoding='utf-8')
    (library / 'instance.xml').write_text('<MA><Fixture><FixtureType name="not a profile"/></Fixture></MA>')
    elsewhere = d / 'unrelated working directory'
    elsewhere.mkdir()
    home = d / 'private home'
    home.mkdir()
    empty = d / 'empty fixture library'
    empty.mkdir()
    env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(home / 'data'), XDG_CONFIG_HOME=str(home / 'config'))
    own = d / 'own.show'
    # The folder is beside bin, not the current working directory. No import flag.
    run(exe, [d / 'first.png', '--new', '',
              f'Patch Fixture 1 At Universe 1 Address 11 Footprint 8 Type "{TYPE_ID}"',
              'Fixture 1 At 50', 'Fixture 1 At Pan 37', 'Fixture 1 At CUSTOM1 25',
              'Store Cue 1', f'Save "{own}"'], elsewhere, env)
    saved = own.read_text()
    assert f'fprofile "{TYPE_ID}"' in saved, saved
    assert f'fslot "{TYPE_ID}" "pan" 6 1 1 32768' in saved, saved
    assert f'fchannelmeta "{TYPE_ID}" "pan" "POSITION" "POSITION"' in saved, saved
    assert f'fset "{TYPE_ID}" "pan" 0 0 "Home" 32768 32768' in saved, saved
    assert 'patch 1 universe=1 address=11 footprint=8' in saved, saved
    assert 'a 1 custom1 25' in saved, saved
    # New process and an explicit empty folder override the external library.
    # The saved show must reconstitute the actual imported physical layout.
    copy = d / 'reopened.show'
    run(exe, [d / 'reopen.png', '--fixtures', empty, own, '', 'Go Cue 1',
              'Fixture 1 At CUSTOM1 42', 'Store Cue 2', f'Save "{copy}"'], elsewhere, env)
    reopened = copy.read_text()
    assert f'fprofile "{TYPE_ID}"' in reopened, reopened
    assert f'fslot "{TYPE_ID}" "pan" 6 1 1 32768' in reopened, reopened
    assert f'fchannelmeta "{TYPE_ID}" "pan" "POSITION" "POSITION"' in reopened, reopened
    assert f'fset "{TYPE_ID}" "pan" 0 0 "Home" 32768 32768' in reopened, reopened
    assert 'a 1 custom1 42' in reopened, reopened
    assert 'patch 1 universe=1 address=11 footprint=8' in reopened, reopened
    assert (d / 'first.png').read_bytes()[:8] == b'\x89PNG\r\n\x1a\n'
    print('Fixture library beside bin discovered from another working directory; imported layout, sparse bytes, custom attribute, reserved footprint and standalone show reopen verified.')
