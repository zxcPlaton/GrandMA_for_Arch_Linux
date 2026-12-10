#!/usr/bin/env python3
"""Copy only reference application/assets into a read-only guest input ISO.

Does not read user shows, profiles, settings or network configuration. Never
executes the copied binaries. Local reference use only; not a publishable bundle.
"""
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path('/root/grandma2-reference')
SOURCE = Path('/mnt/c/Program Files/MA Lighting Technologies/grandma/grandMA2 onPC 3.9.63.11')
DATA = Path('/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63')
EXPECTED = '06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924'


def main():
    root = ROOT / 'input'
    root.mkdir(mode=0o700, exist_ok=True)
    exe = SOURCE / 'gma2onpc.exe'
    with exe.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    if digest != EXPECTED:
        raise SystemExit('Original executable changed; refusing mismatched reference')
    shutil.copytree(SOURCE, root / 'onpc', dirs_exist_ok=True)
    assets = root / 'data'
    assets.mkdir(exist_ok=True)
    allowlist = ['fixtures', 'fixture_layers', 'library', 'lang', 'effects',
                 'bitmaps', 'symbols', 'styles', 'colors', 'colordef.xml']
    archive = ROOT / 'shared-assets.tar'
    if archive.exists():
        # Made by the host Windows tar from this exact allowlist. Avoid the
        # very slow per-file NTFS/WSL bridge; Python's data filter bounds links.
        import tarfile
        with tarfile.open(archive) as bundle:
            members = bundle.getmembers()
            if any(Path(m.name).parts[0] not in allowlist for m in members):
                raise SystemExit('Reference archive contains non-allowlisted paths')
            bundle.extractall(assets, members=members, filter='data')
        copied = allowlist
    else:
        copied = []
        for name in allowlist:
            if (DATA / name).is_dir():
                shutil.copytree(DATA / name, assets / name, dirs_exist_ok=True)
                copied.append(name)
            elif (DATA / name).is_file():
                shutil.copyfile(DATA / name, assets / name)
                copied.append(name)
    demos = Path(__file__).resolve().parents[1] / 'vendor/gma2/demoshows'
    shutil.copytree(demos, assets / 'demoshows', dirs_exist_ok=True)
    manifest = {'source_sha256': digest, 'shared_asset_allowlist': copied,
                'excluded': ['user shows', 'user profiles', 'settings', 'network configuration'],
                'guest_nic': 'none', 'usb_passthrough': False,
                'runtime_url': 'https://aka.ms/vs/17/release/vc_redist.x64.exe'}
    runtime = root / 'vc_redist.x64.exe'
    if not runtime.exists():
        temp = runtime.with_suffix('.part')
        subprocess.run(['curl', '--fail', '--location', '--retry', '2', '--connect-timeout', '20',
                        '--max-time', '180', '--output', str(temp), manifest['runtime_url']], check=True)
        with temp.open('rb') as stream:
            if stream.read(2) != b'MZ':
                raise SystemExit('Microsoft runtime download is not a PE executable')
        temp.replace(runtime)
    with runtime.open('rb') as stream:
        manifest['runtime_sha256'] = hashlib.file_digest(stream, 'sha256').hexdigest()
    (root / 'reference-input.json').write_text(json.dumps(manifest, indent=2))
    subprocess.run(['xorriso', '-as', 'mkisofs', '-quiet', '-J', '-r', '-V', 'ONPCINPUT',
                    '-o', str(ROOT / 'onpc-input.iso'), str(root)], check=True)
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
