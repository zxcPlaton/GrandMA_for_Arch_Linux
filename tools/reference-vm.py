#!/usr/bin/env python3
"""Offline reference Windows VM, not a Linux port or redistribution bundle.

Run in the dedicated GrandMA-Arch-Research WSL distribution. State, Windows
image, answer-file credentials and guest disk stay outside the repository.
Only guest command execution is exposed; no host folders or NIC are attached.
"""
import argparse
import json
import os
import secrets
import shutil
import socket
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path('/root/grandma2-reference')
HERE = Path(__file__).resolve().parent
NS = 'urn:schemas-microsoft-com:unattend'
WCM = 'http://schemas.microsoft.com/WMIConfig/2002/State'
ET.register_namespace('', NS)
ET.register_namespace('wcm', WCM)


def run(*args):
    return subprocess.run(args, check=True, text=True, capture_output=True).stdout


def read_message(stream):
    line = stream.readline(32 * 1024 * 1024)
    if not line or not line.endswith(b'\n'):
        raise RuntimeError('QMP stream closed or message exceeds size limit')
    try:
        value = json.loads(line)
    except (ValueError, UnicodeError) as exc:
        raise RuntimeError('Malformed QMP JSON message') from exc
    if not isinstance(value, dict):
        raise RuntimeError('QMP message is not an object')
    return value


def qmp(command, arguments=None):
    with socket.socket(socket.AddressFamily['AF_UNIX']) as sock:
        sock.settimeout(20)
        sock.connect(str(ROOT / 'qmp.sock'))
        stream = sock.makefile('rwb')
        read_message(stream)

        def request(name, values):
            stream.write((json.dumps({'execute': name, 'arguments': values}) + '\n').encode())
            stream.flush()
            while True:
                result = read_message(stream)
                if 'error' in result:
                    raise RuntimeError(result['error'])
                if 'return' in result:
                    return result['return']
        request('qmp_capabilities', {})
        return request(command, arguments or {})


def element(parent, tag, text=None, **attrs):
    node = ET.SubElement(parent, f'{{{NS}}}{tag}', attrs)
    if text is not None:
        node.text = str(text)
    return node


def component(settings, name):
    return element(settings, 'component', name=name, processorArchitecture='amd64',
                   publicKeyToken='31bf3856ad364e35', language='neutral', versionScope='nonSxS')


def prepare():
    os.umask(0o077)
    ROOT.mkdir(mode=0o700, exist_ok=True)
    seed = ROOT / 'seed'
    seed.mkdir(exist_ok=True)
    (seed / 'REFERENCE.SEED').write_text('Offline grandMA2 reference guest\n')
    shutil.copyfile(HERE / 'reference-guest.ps1', seed / 'reference-guest.ps1')
    password_file = ROOT / 'guest-password.txt'
    if not password_file.exists():
        password_file.write_text('Gma2!' + secrets.token_urlsafe(24))
    password = password_file.read_text().strip()
    tree = ET.Element(f'{{{NS}}}unattend')
    pe = element(tree, 'settings', **{'pass': 'windowsPE'})
    intl = component(pe, 'Microsoft-Windows-International-Core-WinPE')
    for key in ['InputLocale', 'SystemLocale', 'UILanguage', 'UserLocale']:
        element(intl, key, 'en-US')
    setup = component(pe, 'Microsoft-Windows-Setup')
    disk = element(element(setup, 'DiskConfiguration'), 'Disk', **{f'{{{WCM}}}action': 'add'})
    element(disk, 'DiskID', 0)
    element(disk, 'WillWipeDisk', 'true')
    parts = element(disk, 'CreatePartitions')
    mods = element(disk, 'ModifyPartitions')
    for order, kind, size in [(1, 'EFI', 260), (2, 'MSR', 16), (3, 'Primary', None)]:
        p = element(parts, 'CreatePartition', **{f'{{{WCM}}}action': 'add'})
        element(p, 'Order', order)
        element(p, 'Type', kind)
        element(p, 'Size' if size else 'Extend', size if size else 'true')
        if kind != 'MSR':
            m = element(mods, 'ModifyPartition', **{f'{{{WCM}}}action': 'add'})
            element(m, 'Order', order)
            element(m, 'PartitionID', order)
            element(m, 'Format', 'FAT32' if kind == 'EFI' else 'NTFS')
            element(m, 'Label', 'System' if kind == 'EFI' else 'Windows')
            if kind == 'Primary':
                element(m, 'Letter', 'C')
    image = element(element(setup, 'ImageInstall'), 'OSImage')
    metadata = element(element(image, 'InstallFrom'), 'MetaData', **{f'{{{WCM}}}action': 'add'})
    element(metadata, 'Key', '/IMAGE/INDEX')
    element(metadata, 'Value', 1)
    location = element(image, 'InstallTo')
    element(location, 'DiskID', 0)
    element(location, 'PartitionID', 3)
    element(image, 'WillShowUI', 'OnError')
    data = element(setup, 'UserData')
    element(data, 'AcceptEula', 'true')
    element(data, 'FullName', 'Reference')
    element(data, 'Organization', 'Local offline reference')
    specialize = element(tree, 'settings', **{'pass': 'specialize'})
    shell = component(specialize, 'Microsoft-Windows-Shell-Setup')
    element(shell, 'ComputerName', 'GMA2-REFERENCE')
    element(shell, 'TimeZone', 'UTC')
    oobe = element(tree, 'settings', **{'pass': 'oobeSystem'})
    intl = component(oobe, 'Microsoft-Windows-International-Core')
    for key in ['InputLocale', 'SystemLocale', 'UILanguage', 'UserLocale']:
        element(intl, key, 'en-US')
    shell = component(oobe, 'Microsoft-Windows-Shell-Setup')
    screens = element(shell, 'OOBE')
    for key, val in [('HideEULAPage', 'true'), ('HideOnlineAccountScreens', 'true'),
                     ('HideWirelessSetupInOOBE', 'true'), ('ProtectYourPC', '3')]:
        element(screens, key, val)
    account = element(element(element(shell, 'UserAccounts'), 'LocalAccounts'),
                      'LocalAccount', **{f'{{{WCM}}}action': 'add'})
    element(account, 'Name', 'Reference')
    element(account, 'DisplayName', 'Reference')
    element(account, 'Group', 'Administrators')
    secret = element(account, 'Password')
    element(secret, 'Value', password)
    element(secret, 'PlainText', 'true')
    login = element(shell, 'AutoLogon')
    element(login, 'Enabled', 'true')
    element(login, 'LogonCount', 5)
    element(login, 'Username', 'Reference')
    secret = element(login, 'Password')
    element(secret, 'Value', password)
    element(secret, 'PlainText', 'true')
    first = element(element(shell, 'FirstLogonCommands'), 'SynchronousCommand', **{f'{{{WCM}}}action': 'add'})
    element(first, 'Order', 1)
    element(first, 'Description', 'Offline reference serial agent')
    script = "$d=Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=5'|Where-Object{Test-Path ($_.DeviceID+'\\REFERENCE.SEED')}|Select-Object -First 1; & ($d.DeviceID+'\\reference-guest.ps1')"
    element(first, 'CommandLine', 'powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "' + script + '"')
    ET.ElementTree(tree).write(seed / 'Autounattend.xml', encoding='utf-8', xml_declaration=True)
    print(run('xorriso', '-as', 'mkisofs', '-quiet', '-J', '-r', '-V', 'REFERENCE',
              '-o', str(ROOT / 'seed.iso'), str(seed)))
    if not (ROOT / 'windows.qcow2').exists():
        print(run('qemu-img', 'create', '-f', 'qcow2', str(ROOT / 'windows.qcow2'), '80G'))
    if not (ROOT / 'OVMF_VARS.fd').exists():
        shutil.copyfile('/usr/share/edk2/x64/OVMF_VARS.4m.fd', ROOT / 'OVMF_VARS.fd')
    (ROOT / 'tpm').mkdir(exist_ok=True)
    print('Prepared seed and sparse 80 GiB guest disk; no host folders in guest.')


def start():
    if (ROOT / 'qmp.sock').exists():
        try:
            print(qmp('query-status'))
            raise SystemExit('VM already running; refusing duplicate launch')
        except (ConnectionRefusedError, FileNotFoundError):
            (ROOT / 'qmp.sock').unlink(missing_ok=True)
    if not (ROOT / 'Windows11EnterpriseLTSC.iso').exists():
        raise SystemExit('Verified-size Microsoft ISO missing')
    os.umask(0o077)
    run('swtpm', 'socket', '--tpm2', '--tpmstate', f'dir={ROOT}/tpm',
        '--ctrl', f'type=unixio,path={ROOT}/tpm.sock,mode=0600',
        '--flags', 'not-need-init', '--daemon', '--pid', f'file={ROOT}/swtpm.pid')
    command = ['qemu-system-x86_64', '-name', 'GMA2-offline-reference',
               '-machine', 'q35,accel=kvm,smm=on', '-cpu', 'host,-vmx,hv_relaxed,hv_vapic,hv_time',
               '-smp', '4', '-m', '4096', '-nic', 'none', '-display', 'none', '-vga', 'std',
               '-monitor', 'none', '-parallel', 'none',
               '-drive', 'if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.secboot.4m.fd',
               '-drive', f'if=pflash,format=raw,unit=1,file={ROOT}/OVMF_VARS.fd',
               '-chardev', f'socket,id=tpmsock,path={ROOT}/tpm.sock',
               '-tpmdev', 'emulator,id=tpm0,chardev=tpmsock', '-device', 'tpm-tis,tpmdev=tpm0',
               '-drive', f'file={ROOT}/windows.qcow2,if=ide,index=0,format=qcow2',
               '-drive', f'file={ROOT}/Windows11EnterpriseLTSC.iso,if=ide,index=2,media=cdrom,format=raw,readonly=on',
               '-drive', f'file={ROOT}/seed.iso,if=ide,index=3,media=cdrom,format=raw,readonly=on',
               '-boot', 'once=d,order=c,menu=off',
               '-chardev', f'socket,id=serial0,path={ROOT}/serial.sock,server=on,wait=off',
               '-serial', 'chardev:serial0',
               '-qmp', f'unix:{ROOT}/qmp.sock,server=on,wait=off',
               '-pidfile', str(ROOT / 'qemu.pid'), '-daemonize', '-D', str(ROOT / 'qemu.log')]
    # Save the exact argv for auditing NIC, filesystem and passthrough isolation.
    (ROOT / 'launch.json').write_text(json.dumps(command, indent=2))
    print(run(*command))
    print(json.dumps(qmp('query-status')))
    print(json.dumps(qmp('query-pci')))


def guest(script, timeout):
    ident = secrets.token_hex(8)
    with socket.socket(socket.AddressFamily['AF_UNIX']) as sock:
        sock.settimeout(timeout)
        sock.connect(str(ROOT / 'serial.sock'))
        stream = sock.makefile('rwb')
        stream.write((json.dumps({'id': ident, 'script': script}) + '\n').encode())
        stream.flush()
        while True:
            line = stream.readline(32 * 1024 * 1024)
            if not line:
                raise RuntimeError('Guest serial stream closed')
            try:
                answer = json.loads(line)
            except (ValueError, UnicodeError):
                continue
            if answer.get('id') == ident:
                print(json.dumps(answer, ensure_ascii=False))
                if not answer.get('ok'):
                    raise SystemExit(1)
                return


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['prepare', 'start', 'status', 'screenshot', 'enter', 'stop', 'guest'])
    parser.add_argument('--script')
    parser.add_argument('--timeout', type=float, default=30)
    parser.add_argument('--output', default=str(ROOT / 'screen.png'))
    args = parser.parse_args()
    if args.action == 'prepare':
        prepare()
    elif args.action == 'start':
        start()
    elif args.action == 'status':
        print(json.dumps(qmp('query-status')))
    elif args.action == 'enter':
        print(qmp('send-key', {'keys': [{'type': 'qcode', 'data': 'ret'}]}))
    elif args.action == 'stop':
        print(qmp('system_powerdown'))
    elif args.action == 'guest':
        if not args.script:
            parser.error('--script required')
        guest(args.script, args.timeout)
    elif args.action == 'screenshot':
        output = str(Path(args.output).resolve())
        qmp('screendump', {'filename': output, 'format': 'png'})
        print(output)


if __name__ == '__main__':
    main()
