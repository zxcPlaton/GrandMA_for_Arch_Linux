#!/usr/bin/env python3
"""Create the portable Linux archive from an explicit six-file allowlist.

The executable is built separately. Never archive a build or fixture directory;
the operator may have put private shows or manufacturer profiles in either.
"""
import argparse
import gzip
import io
import re
import tarfile
from pathlib import Path

def build_archive(build: Path, version: str, dest: Path):
    if not re.fullmatch(r"v[0-9]+[.][0-9]+[.][0-9]+(?:-[a-zA-Z0-9.]+)?",version):
        raise ValueError("use a complete version tag, e.g. v1.38.0")
    repo=Path(__file__).resolve().parents[1]
    root=f"gma2port-{version}-linux-x86_64"
    entries={}
    for name in ("gma2-port","gma2-show"):
        data=(build/name).read_bytes()
        if data[:6]!=b"\x7fELF\x02\x01" or data[18:20]!=b"\x3e\x00":
            raise ValueError(f"{name} must be a Linux x86-64 ELF")
        entries[f"bin/{name}"]=(0o755,data)
    for name in ("LICENSE","fixtures/README.md","shows/README.md"):
        entries[name]=(0o644,(repo/name).read_bytes())
    entries["INSTALL.md"]=(0o644,(repo/"packaging/portable-INSTALL.md").read_text().replace("@VERSION@",version).encode())
    dest.mkdir(parents=True,exist_ok=True)
    target=dest/(root+".tar.gz")
    with target.open("xb") as file, gzip.GzipFile(filename="",fileobj=file,mode="wb",mtime=0) as compressed, tarfile.open(fileobj=compressed,mode="w",format=tarfile.USTAR_FORMAT) as tar:
        for folder in ("","bin","fixtures","shows"):
            node=tarfile.TarInfo(root+("/"+folder if folder else ""));node.type=tarfile.DIRTYPE;node.mode=0o755;tar.addfile(node)
        for name,(mode,body) in sorted(entries.items()):
            node=tarfile.TarInfo(root+"/"+name);node.mode=mode;node.size=len(body)
            tar.addfile(node,io.BytesIO(body))
    return target

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build",type=Path);parser.add_argument("version");parser.add_argument("output",type=Path)
    a=parser.parse_args();print(build_archive(a.build,a.version,a.output))
