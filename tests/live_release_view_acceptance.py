"""Ordinary release-archive launch: mouse-only Stage and independent View recall.

No CLI commands, --new, fixtures, show inputs, output flags or vendor assets.
Only the name of the view is typed, into its modal name editor. The optional
Arch bootstrap mode runs the actual extracted executable in an isolated Arch
userland. --arch-native-server additionally runs stock Arch Xvfb/XKB in that
root; only XTest/image capture remain on the host.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
import tarfile

from PIL import ImageChops
from live_x11_driver import Desk


def same(a, b, rect):
    return ImageChops.difference(a.crop(rect), b.crop(rect)).getbbox() is None


def preview_pixels(img, rect):
    left, top, width, height = rect
    pixel = img.convert("RGB").load()
    result = []
    for y in range(20):
        row=[]
        for x in range(36):
            samples=[pixel[left+(8*x+2*i+1)*width//(8*36),
                           top+(8*y+2*j+1)*height//(8*20)] for j in range(4) for i in range(4)]
            r,g,b=(sum(c[k] for c in samples)//16 for k in range(3))
            row.append(f"{((r>>3)<<11)|((g>>2)<<5)|(b>>3):04x}")
        result.append("".join(row))
    return result


def arch_prefix(root):
    return [
        "bwrap", "--die-with-parent", "--unshare-user", "--uid", "0", "--gid", "0",
        "--ro-bind", str(root.resolve()), "/", "--dev", "/dev", "--proc", "/proc",
        "--tmpfs", "/tmp", "--unsetenv", "LD_PRELOAD", "--unsetenv", "LD_LIBRARY_PATH",
    ]


def launch_command(package, session, args):
    binary = package / "bin/gma2-port"
    if not args.arch_root:
        if args.arch_native_server or args.arch_x11:
            raise ValueError("An Arch runtime option requires --arch-root")
        return [str(binary)]
    if not args.tcp_loopback:
        raise ValueError("Arch bootstrap isolation needs authenticated --tcp-loopback")
    prefix = arch_prefix(args.arch_root)
    if args.arch_native_server:
        if args.arch_x11:
            raise ValueError("Native Arch server mode uses installed Arch libraries, not --arch-x11 overlay")
    else:
        if not args.arch_x11:
            raise ValueError("Arch app with host Xvfb needs --arch-x11 runtime overlay")
        prefix += ["--ro-bind", str(args.arch_x11.resolve()), "/mnt",
                   "--setenv", "LD_LIBRARY_PATH", "/mnt/usr/lib"]
    return [*prefix,
        "--ro-bind", str(package), "/opt", "--bind", str(session), "/root",
        "--chdir", "/opt", "--setenv", "HOME", "/root", "--setenv", "XAUTHORITY", "/root/auth",
        "--setenv", "XDG_CONFIG_HOME", "/root/config", "--setenv", "XDG_DATA_HOME", "/root/data",
        "--", "/opt/bin/gma2-port",
    ]


def arch_server_command(session, args):
    """Native X server in an isolated Arch root, connected via cookie-gated TCP."""
    if not args.arch_native_server:
        return None
    assert (args.arch_root/"usr/bin/Xvfb").is_file(), "Arch root needs stock Xvfb and XKB dependencies"
    # Xvfb writes only to disposable /tmp. The authentication file is in the
    # private test session mount. Keep the network namespace for the localhost
    # client; all other effects stay on the private root/session.
    return [*arch_prefix(args.arch_root), "--unshare-pid", "--unshare-ipc", "--unshare-uts",
            "--ro-bind", str(session), "/root", "--setenv", "HOME", "/root",
            "--setenv", "XAUTHORITY", "/root/auth", "--chdir", "/", "--", "/usr/bin/Xvfb"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive", type=Path, help="Release tar.gz (or empty-data package directory for development)")
    p.add_argument("xvfb", type=Path, help="Host Xvfb path (ignored with --arch-native-server)")
    p.add_argument("output", type=Path, help="Fresh private evidence directory")
    p.add_argument("--tcp-loopback", action="store_true")
    p.add_argument("--display-number", type=int, default=199)
    p.add_argument("--arch-root", type=Path)
    p.add_argument("--arch-x11", type=Path)
    p.add_argument("--arch-native-server", action="store_true", help="Use stock Xvfb and installed libraries from --arch-root")
    args = p.parse_args()
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=False)
    # Never launch an existing installed desk, reuse a user's home/profile, or
    # modify a caller's copy of the archive/package. Extract into a fresh dir.
    archive_sha = None
    if args.archive.is_dir():
        package = root / "package"
        shutil.copytree(args.archive, package)
    else:
        archive_sha = hashlib.sha256(args.archive.read_bytes()).hexdigest()
        dest = root / "extracted"
        dest.mkdir()
        with tarfile.open(args.archive, "r:gz") as tar:
            tar.extractall(dest, filter="data")
        children = list(dest.iterdir())
        assert len(children) == 1 and children[0].is_dir(), children
        package = children[0]
    binary = package / "bin/gma2-port"
    assert binary.is_file(), binary
    for folder in ("fixtures", "shows"):
        # Release folders may contain instruction/placeholder files, not user data.
        for entry in (package/folder).rglob("*"):
            assert not entry.is_symlink(), entry
            if entry.is_file():
                assert entry.name.lower() in {"readme", "readme.md", ".gitkeep"}, entry
    session = root / "session"
    cmd = launch_command(package, session, args)
    env = {"HOME": str(session), "XDG_DATA_HOME": str(session/"data")}
    server_cmd = arch_server_command(session, args)
    s = Desk(binary, args.xvfb, session, number=args.display_number, tcp_loopback=args.tcp_loopback,
             launch_argv=cmd, launch_cwd=package, env_overrides=env,
             xvfb_argv=server_cmd, xvfb_auth="/root/auth" if server_cmd else None)
    # Exclude mutable command response, focus indicator and encoders. Compare
    # all panel pixels, not a single UI/icon pixel or stdout alone.
    panel = (15, 45, 1065, 550)
    sentinel_region = (15, 27, 1065, 550)
    profile = session / "config/gma2port/views-v1.txt"
    try:
        s.wait_log("default holds 0 fixture(s)")
        if shutil.which("xdpyinfo"):
            (root/"display-info.txt").write_text(subprocess.check_output(["xdpyinfo"], env=s.env, text=True))
        initial = s.grab("01-ordinary-start")
        # Real uncovered workspace in the ordinary command screen; no Window command.
        s.click_wait(360, 500, "basic-window: opened screen=0")
        s.grab("02-create-basic-window")
        s.click_wait(521, 284, "basic-window: tab=4")
        s.grab("03-other-stage-tile")
        s.click_wait(484, 445, "basic-window: opened Stage with native 3D")
        command_stage = s.grab("04-initial-stage")
        command_stage_region = (560, 319, 735, 460)
        assert not same(initial, command_stage, command_stage_region), "Stage had no visible effect"

        # Put a Stage in *Plan* mode on another screen first. This detects both
        # destruction of another screen and cross-screen leakage of the 3D mode.
        s.click_wait(1230, 555, "console: Screen 3 -> view 5")
        empty3 = s.grab("05-screen3-empty")
        s.click_wait(360, 340, "basic-window: opened screen=5")
        s.numbered_menu(521, 284, "basic-window: tab=4")
        s.numbered_menu(484, 445, "basic-window: opened Stage with native 3D")
        screen3_stage3d = s.grab("06a-screen3-stage-3d")
        s.click_wait(55, 70, "stage-3d: control=0 enabled=0 ok=1")
        sentinel = s.grab("06b-screen3-plan-sentinel")
        assert not same(empty3, sentinel, sentinel_region), "Plan window did not appear"
        assert not same(screen3_stage3d, sentinel, panel), "Stage Plan control did not change panel"

        s.click_wait(1230, 478, "console: Screen 2 -> view 4")
        empty2 = s.grab("07-screen2-empty")
        s.click_wait(360, 340, "basic-window: opened screen=4")
        s.numbered_menu(521, 284, "basic-window: tab=4")
        s.numbered_menu(484, 445, "basic-window: opened Stage with native 3D")
        stage = s.grab("08-screen2-stage")
        assert not same(empty2, stage, panel), "Stage did not appear on Screen 2"
        s.wing(True);s.click_wait(778, 384, "console: Store -> line='Store ");s.wing(False)
        before_store=s.grab("08a-actual-view-pixels")
        s.numbered_view(1, "view-button: store dialog screen=2 slot=1")
        s.type("Stage view")  # Name editor only, not a command line submission.
        s.grab("09-store-view-name")
        s.click_wait(668, 565, "view-button: stored screen=2 slot=1 id=1")
        s.wait_log("view-profile: save ok=1")
        # Store a second view in actual Plan mode, with the same window and
        # geometry. The two snapshots must restore different render modes.
        s.click_wait(55, 70, "stage-3d: control=0 enabled=0 ok=1")
        plan = s.grab("09a-screen2-plan")
        assert not same(stage, plan, panel), "Plan view had no visible effect"
        s.wing(True);s.click_wait(778, 384, "console: Store -> line='Store ");s.wing(False)
        s.numbered_view(2, "view-button: store dialog screen=2 slot=2")
        # Accept the proposed default name, then label the saved View via the
        # actual Assign key twice and the same view button, like chapter 3.
        start = len(s.logs())
        s.click_wait(668, 565, "view-button: stored screen=2 slot=2 id=2")
        assert 'view 2 "View 2" ' in profile.read_text(), "Default View name not saved"
        s.wing(True);s.click(940,98);s.click(940,98);s.wing(False)
        s.numbered_view(2,"view-button: rename dialog id=2")
        s.type("Plan view");s.click_wait(668,565,"view-button: renamed id=2")
        assert 'view 2 "Plan view" ' in profile.read_text(), "Rename must replace, not append"
        bounds=tuple(map(int,re.search(r"view-button: thumbnail area=(\d+),(\d+),(\d+),(\d+)",s.logs()).groups()))
        lines=profile.read_text().splitlines();i=lines.index("thumbnail RGB565 36 20")+1
        assert lines[i:i+20]==preview_pixels(before_store,bounds), "Preview is not the captured desk pixels"
        assert len(set("".join(lines[i:i+20])[j:j+4] for j in range(0,36*20*4,4)))>4

        s.wait_log("view-profile: save ok=1", start)
        profile_bytes = profile.read_bytes()
        assert "view 1 \"Stage view\" 1\n" in profile_bytes.decode()
        assert "view 2 \"Plan view\" 1\n" in profile_bytes.decode()
        assert [" ".join(x.split()[:4]) for x in profile_bytes.decode().splitlines() if x.startswith("screen ")] == ["screen 2 0 1", "screen 2 0 0"]
        assert "button 2 1 1\n" in profile_bytes.decode()
        assert "button 2 2 2\n" in profile_bytes.decode()

        # Clear removes only the currently active screen, then recall via V1.
        s.click_wait(360, 500, "basic-window: opened screen=4")
        s.numbered_menu(559, 253, "basic-window: cleared active screen=4")
        cleared = s.grab("10-screen2-cleared")
        assert same(empty2, cleared, panel), "Screen 2 is not empty after clear"
        s.click_wait(1230, 555, "console: Screen 3 -> view 5")
        assert same(sentinel, s.grab("11-screen3-after-clear"), sentinel_region), "Screen 3 affected by clear"
        s.click_wait(1230, 478, "console: Screen 2 -> view 4")
        s.numbered_view(1, "view-button: recalled screen=2 slot=1")
        assert same(stage, s.grab("12-screen2-recalled"), panel), "Screen 2 3D view did not restore panel"
        s.numbered_view(2, "view-button: recalled screen=2 slot=2")
        assert same(plan, s.grab("12a-screen2-plan-recalled"), panel), "Screen 2 Plan view did not restore panel"
        s.numbered_view(1, "view-button: recalled screen=2 slot=1")
        assert same(stage, s.grab("12b-screen2-3d-recalled-again"), panel), "3D recall from Plan failed"
        s.click_wait(1230, 555, "console: Screen 3 -> view 5")
        assert same(sentinel, s.grab("13-screen3-after-recall"), sentinel_region), "Screen 3 affected by recall"
        s.numbered_command()
        assert same(command_stage, s.grab("14-command-screen-unchanged"), command_stage_region)
        assert "cmd: \"" not in s.logs(), "Unexpected command line submission"
        assert profile.read_bytes() == profile_bytes

        # A new ordinary process must load the same profile. The other screen
        # arrangement was never stored and is not expected to survive restart.
        s.restart()
        s.wait_log("view-profile: load ok=1")
        s.click_wait(1230, 478, "console: Screen 2 -> view 4")
        s.grab("15-restart-screen2-before-recall")
        s.numbered_view(1, "view-button: recalled screen=2 slot=1")
        assert same(stage, s.grab("16-restart-screen2-recalled"), panel), "Persisted 3D view did not restore after restart"
        s.numbered_view(2, "view-button: recalled screen=2 slot=2")
        assert same(plan, s.grab("16a-restart-screen2-plan-recalled"), panel), "Persisted Plan view did not restore after restart"
        s.click_wait(1230, 555, "console: Screen 3 -> view 5")
        assert same(empty3, s.grab("17-restart-screen3-empty"), sentinel_region), "Unexpected persisted Screen 3 contents"
        assert profile.read_bytes() == profile_bytes
        assert "cmd: \"" not in s.logs(), "Unexpected command line submission after restart"
        results = {
            "archive_sha256": archive_sha,
            "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
            "arch_bootstrap_userland": bool(args.arch_root),
            "arch_native_xvfb": args.arch_native_server,
            "arch_native_xvfb_sha256": hashlib.sha256((args.arch_root/"usr/bin/Xvfb").read_bytes()).hexdigest()
                if args.arch_native_server else None,
            "ordinary_no_argument_launch": True,
            "mouse_other_stage": True,
            "mouse_screen2_store_clear_recall": True,
            "screen3_sentinel_unchanged_after_clear_and_recall": True,
            "command_screen_unchanged": True,
            "ordinary_restart_persisted_view_recall": True,
            "both_3d_and_plan_view_modes_survive_restart": True,
            "other_screen_plan_mode_unchanged": True,
            "command_line_submissions": 0,
            "vendor_or_user_data_used": False,
            "lighting_output_flags": [],
            "stored_thumbnail_matches_actual_workspace_pixels": True,
            "mouse_double_assign_relabels_default_view": True,
            "not_tested": ["full Arch desktop", "makepkg", "physical lighting output", "complete MA2 parity"],
        }
        (root/"results.json").write_text(json.dumps(results, indent=2)+"\n")
        print(json.dumps(results, indent=2), flush=True)
    finally:
        s.close()


if __name__ == "__main__":
    main()
