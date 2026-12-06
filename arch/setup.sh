#!/usr/bin/env bash
set -euo pipefail
# Run only inside the dedicated GrandMA-Arch-Research WSL distribution.
source /etc/os-release
[[ "$ID" == arch ]] || { echo 'Arch Linux required' >&2; exit 1; }
[[ "$(uname -m)" == x86_64 ]] || { echo 'x86_64 required' >&2; exit 1; }
if ! grep -q '^Server[[:space:]]*=' /etc/pacman.d/mirrorlist; then
  cp -n /etc/pacman.d/mirrorlist /etc/pacman.d/mirrorlist.bootstrap
  printf 'Server = https://geo.mirror.pkgbuild.com/$repo/os/$arch\n' >> /etc/pacman.d/mirrorlist
fi
pacman-key --init
pacman-key --populate archlinux
pacman -Syu --needed --noconfirm base-devel cmake ninja python libx11 libxext libxi libxrandr mesa xorg-server-xvfb
printf '\nResearch toolchain:\n'
gcc --version | head -1
cmake --version | head -1
python --version
