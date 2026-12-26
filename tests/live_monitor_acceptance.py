"""Real, no-output X11 acceptance of MA2's Info and monitor windows.

An ordinary no-arguments launch in a fresh writable profile, Create Basic
Window mouse clicks, typed synthetic cues/notes, actual timer/live playback
controls, persisted named View and own-show roundtrip. No native fixture or
private show is opened. No Art-Net/sACN/MIDI/output or device flags.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import time

from PIL import ImageChops
from live_x11_driver import Desk
from live_release_view_acceptance import launch_command, arch_server_command


def changed(a, b, rect):
    return ImageChops.difference(a.crop(rect).convert("RGB"), b.crop(rect).convert("RGB")).getbbox() is not None


def pixel_count(image, rect, rgb):
    return sum(color == rgb for color in image.crop(rect).convert("RGB").getdata())


def fresh_frame(screen):
    # One real first-created window uses the factory workspace proportions,
    # one-pixel workspace inset, normal first-column gap, and 4/5 height.
    # This gate never moves/resizes it or creates a second pane on that host.
    width = 1280 * (1083 if screen >= 5 else 1622) // (1266 if screen >= 5 else 1877)
    area_w = width - 2
    area_h = (800 if screen >= 5 else int(800 * .7309)) - 2
    gap = max(1, area_w // 60)
    return 1 + gap, 1, area_w - 2 * gap, area_h * 4 // 5


def title_height(frame):
    _, _, w, h = frame
    return min(38, max(18, min(h // 4, w // 5)))


def title_button(frame, kind, i, timer_mode=False):
    x, y, w, h = frame
    title_w = w * ((52 if timer_mode else 88) if kind == "Clock" else 39 if kind == "Sequence Info" else 40) // 100
    count = 4 if kind != "Clock" or timer_mode else 1
    idx = i if count == 4 else 0
    return (x + title_w + round((idx + .5) * (w - title_w) / count), y + title_height(frame) // 2)


def monitor_body(frame):
    x, y, w, h = frame
    th = title_height(frame)
    return x + 3, y + th + 4, x + w - 4, y + h - 4


def row_point(frame, kind, row):
    x, y, w, h = frame
    title_h = title_height(frame)
    if kind == "Sequence Info":
        return x + min(100, w // 4), y + title_h + 2 + 15 * row + 7
    if kind == "Running Playbacks":
        return x + min(100, w // 4), y + title_h + 1 + title_h + 17 + 17 * row + 8
    if kind == "Running Effects":
        return x + min(100, w // 4), y + title_h + 1 + title_h + 2 + title_h + 17 * row + 8
    raise AssertionError(kind)


def playback_button(frame, i):
    x, y, w, h = frame
    th = title_height(frame)
    return x + round((i + .5) * w / 4), y + h - 1 - th // 2


def local_all_off(frame):
    x, y, w, _ = frame
    th = title_height(frame)
    return x + w - th - 5, y + th + 1 + th + 2 + th // 2


def info_body(frame):
    x, y, w, h = frame
    top = min(32, max(16, w * 32 // 600))
    return x + 5, y + top + max(1, w // 300) + 6, x + w - 25, y + h - 25


def info_link(frame):
    x, y, w, _ = frame
    return x + w * 92 // 100, y + 16


def info_choice(frame, i):
    x, y, w, h = frame
    th = min(32, max(16, w * 32 // 600))
    by = y + th + max(1, w // 300)
    rh = min(th, (h - th - max(1, w // 300) - 4) // 5)
    mw = max(w - w * 504 // 600, th * 6)
    return x + w - mw // 2 - 2, by + 2 + rh * i + rh // 2


def own_notes(path):
    notes = {}
    for kind, primary, secondary, raw in re.findall(r"^info-note (\w+) (\d+) (\d+) ([0-9a-fA-F]+)$", path.read_text(), re.M):
        notes[(kind, int(primary), int(secondary))] = bytes.fromhex(raw).decode("utf-8")
    return notes


def save_view(desk, screen, slot, name):
    desk.wing(True)
    desk.overlay_key("Store", "console: Store -> line='Store ")
    desk.wing(False)
    desk.numbered_view(slot, f"view-button: store dialog screen={screen} slot={slot}")
    desk.type(name)
    desk.key("Return", wait=.3)
    desk.wait_log(f"view-button: stored screen={screen} slot={slot}")
    desk.wait_log("view-profile: save ok=1")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("xvfb", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--display-number", type=int, default=482)
    parser.add_argument("--tcp-loopback", action="store_true")
    parser.add_argument("--arch-root", type=Path)
    parser.add_argument("--arch-x11", type=Path)
    parser.add_argument("--arch-native-server", action="store_true")
    parser.add_argument("--expected-sha")
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    package = root / "package"
    (package / "bin").mkdir(parents=True)
    elf = package / "bin/gma2-port"
    shutil.copy2(args.binary, elf)
    digest = hashlib.sha256(elf.read_bytes()).hexdigest()
    if args.expected_sha:
        assert digest == args.expected_sha, (digest, args.expected_sha)
    session = root / "session"
    app = launch_command(package, session, args)
    server = arch_server_command(session, args)
    if args.arch_root:
        app[app.index("--chdir") + 1] = "/root"
    desk = Desk(elf, args.xvfb, session, number=args.display_number, tcp_loopback=args.tcp_loopback,
                launch_argv=app, launch_cwd=session, xvfb_argv=server,
                xvfb_auth="/root/auth" if server else None,
                env_overrides={"HOME": str(session), "XDG_DATA_HOME": str(session / "data"), "TZ": "UTC"})
    # ScreenView serialization is not public screen numbering; check the real
    # menu opening message for the selected client, not just a command shortcut.
    view_enum = {2: 4, 3: 5, 4: 6, 5: 2, 6: 3}

    def create(screen, tab, index, label, title_color=(0, 0, 117)):
        desk.screen(screen)
        desk.click_wait(360, 340, f"basic-window: opened screen={view_enum[screen]}")
        desk.basic_tab(tab)
        desk.basic_item(index, f"basic-window: created cell=1 type={label}")
        frame = fresh_frame(screen)
        img = desk.grab(f"{screen}-{label.lower().replace(' ', '-')}-created").convert("RGB")
        x, y, w, h = frame
        # The distinctive blue title proves that the actual first full-frame
        # renderer appeared rather than a generic "unsupported" placeholder.
        assert pixel_count(img, (x, y, x + w // 3, y + 28), title_color) > 400, label
        return frame

    def click_at(point):
        desk.click(*point, wait=.28)

    def await_capture(name, test, timeout=12):
        # XTest and application command logging are asynchronous. Preserve
        # the exact visual predicate, but wait for the real resulting paint.
        until=time.monotonic()+timeout
        while time.monotonic()<until:
            capture=desk.grab(name).convert("RGB")
            if test(capture):return capture
            time.sleep(.10)
        raise AssertionError(f"Expected actual repaint not observed: {name}")

    def monitor_title(point, kind):
        mark=len(desk.logs());click_at(point)
        desk.wait_log(f"monitor-window: kind={kind} cell=0 editor=0 ok=1",mark)

    def no_output():
        frames=re.findall(r"^tick: .*?frames=(\d+)",desk.logs(),re.M)
        assert frames and set(frames)=={"0"}

    def verify_note_save(name, expected):
        path = session / name
        desk.select_window(1)
        desk.cmd(f"Save {name}")
        notes = own_notes(path)
        assert notes == expected, notes
        return path

    try:
        # Distinct real cue identity and physical assignments; deliberate
        # fixture patching touches only the synthetic software show.
        desk.cmd("Patch Fixture 11 At Universe 1 Address 11 Type Dimmer")
        desk.cmd("Patch Fixture 12 At Universe 1 Address 12 Type Dimmer")
        for seq, cue, level in [(12, 1, 25), (12, 2, 60), (23, 1, 80)]:
            desk.cmd(f"Fixture 11 At {level}")
            desk.cmd(f"Store Sequence {seq} Cue {cue}")
            for _ in range(3):
                desk.cmd("Clear")
        desk.cmd("Assign Executor 1 Sequence 12")
        desk.cmd("Assign Executor 201 Sequence 12")
        desk.cmd("Assign Executor 2 Sequence 23")
        desk.cmd("Select Executor 1")
        desk.cmd("Go Executor 201")

        # Sequence Info: actual active cue heading yellow, other cue heading
        # green, and a real modal editor sharing cue-owned note text.
        seq_frame = create(2, 4, 11, "Sequence Info")
        baseline = desk.grab("sequence-info-empty-notes").convert("RGB")
        x, y, w, h = seq_frame
        roi = monitor_body(seq_frame)
        assert pixel_count(baseline, roi, (0, 220, 0)) > 2
        click_at(title_button(seq_frame, "Sequence Info", 3))  # Edit
        click_at(row_point(seq_frame, "Sequence Info", 0))
        modal = desk.grab("sequence-info-edit-cue").convert("RGB")
        assert changed(baseline, modal, roi), "Edit Info modal did not open"
        desk.type("Cue line one")
        desk.key("Return", shift=True)
        desk.type("Cue line two")
        mark = len(desk.logs())
        desk.key("Return", wait=.3)
        desk.wait_log("monitor-edit: kind=3 editor=0 ok=1", mark)
        cue_note = "Cue line one\nCue line two"
        edited = desk.grab("sequence-info-edited").convert("RGB")
        assert changed(baseline, edited, roi), "Cue note did not render"
        click_at(title_button(seq_frame, "Sequence Info", 3))  # leave transient Edit mode
        edited = desk.grab("sequence-info-edit-off").convert("RGB")
        # Show Empty removes cue 2 without a note, then preserve the setting
        # through a named View, toggle away and recall that original View.
        click_at(title_button(seq_frame, "Sequence Info", 2))
        compact = desk.grab("sequence-info-show-empty-off").convert("RGB")
        assert changed(edited, compact, roi)
        assert pixel_count(compact, roi, (0, 220, 0)) < pixel_count(edited, roi, (0, 220, 0))
        save_view(desk, 2, 1, "Cue notes")
        click_at(title_button(seq_frame, "Sequence Info", 2))
        unfiltered = desk.grab("sequence-info-show-empty-on").convert("RGB")
        assert changed(compact, unfiltered, roi)
        desk.numbered_view(1, "view-button: recalled screen=2 slot=1")
        recalled = desk.grab("sequence-info-view-recalled").convert("RGB")
        assert not changed(compact, recalled, roi), "View recall lost monitor settings"

        # Info is NOT Sequence Info: default selected executor is bound to
        # the assigned sequence's own note; then Link Current Cue edits the
        # very same cue note written in Sequence Info, not another window copy.
        info_frame = create(3, 4, 8, "Info", (0, 0, 127))
        left, top, right, bottom = info_body(info_frame)
        click_at((left + 1, top + 1))
        mark = len(desk.logs())
        desk.type("Sequence object note")
        desk.key("Return")
        desk.type("Separate line")
        desk.wait_log("info-window: object note edited", mark)
        click_at(info_link(info_frame))
        desk.click_wait(*info_choice(info_frame, 2), "info-window: link=2")
        current = desk.grab("info-linked-current-cue").convert("RGB")
        click_at((left + 100, top + 40))
        desk.key("End")
        mark = len(desk.logs())
        desk.type(" edited")
        desk.wait_log("info-window: object note edited", mark)
        changed_note = desk.grab("info-current-cue-edited").convert("RGB")
        assert changed(current, changed_note, (left, top, right, bottom))
        expected = {("sequence", 12, 0): "Sequence object note\nSeparate line",
                    ("cue", 12, 1): cue_note + " edited"}
        verify_note_save("monitor-notes.show", expected)

        # Real Clock: system time must keep changing while idle (not just
        # redraw after a click); Timecode mode does not pretend a signal;
        # Timer mode uses actual Stopwatch 1's elapsed, paused and reset states.
        clock_frame = create(4, 4, 2, "Clock")
        clock_roi = monitor_body(clock_frame)
        clock0 = desk.grab("clock-system-t0").convert("RGB")
        time.sleep(1.25)
        clock1 = desk.grab("clock-system-t1").convert("RGB")
        assert changed(clock0, clock1, clock_roi), "Idle system clock did not advance"
        click_at(title_button(clock_frame, "Clock", 3))
        tc = desk.grab("clock-timecode-unavailable").convert("RGB")
        assert changed(clock1, tc, clock_roi)
        assert pixel_count(tc, clock_roi, (245, 195, 0)) == 0, "Fabricated yellow clock digits in unavailable Timecode"
        click_at(title_button(clock_frame, "Clock", 3))
        timer = desk.grab("clock-timer-reset").convert("RGB")
        assert pixel_count(timer, clock_roi, (129, 121, 255)) > 300, "Timer mode does not render real stopwatch"
        click_at(title_button(clock_frame, "Clock", 0, timer_mode=True))
        time.sleep(1.2)
        running = desk.grab("clock-timer-running").convert("RGB")
        assert changed(timer, running, clock_roi)
        click_at(title_button(clock_frame, "Clock", 0, timer_mode=True))
        paused = desk.grab("clock-timer-paused").convert("RGB")
        time.sleep(.8)
        paused_later = desk.grab("clock-timer-stays-paused").convert("RGB")
        assert not changed(paused, paused_later, clock_roi)
        click_at(title_button(clock_frame, "Clock", 1, timer_mode=True))
        reset = desk.grab("clock-timer-reset-again").convert("RGB")
        assert not changed(timer, reset, clock_roi), "Reset did not return real timer to zero"

        # Running Playbacks operates independent actual sequence playheads:
        # selecting a row does not Go, Link Encoders actions do, Off mode
        # releases only the clicked sequence even with another active.
        desk.select_window(1)
        desk.cmd("Go Executor 2")
        pb_frame = create(5, 3, 4, "Running Playbacks")
        playback_roi = monitor_body(pb_frame)
        playback = desk.grab("playbacks-two-active").convert("RGB")
        assert pixel_count(playback, playback_roi, (98, 96, 0)) > 1000
        click_at(title_button(pb_frame, "Running Playbacks", 2))
        click_at(row_point(pb_frame, "Running Playbacks", 0))
        selected = desk.grab("playback-row-selected-no-go").convert("RGB")
        assert changed(playback, selected, playback_roi)
        mark = len(desk.logs())
        click_at(playback_button(pb_frame, 1))
        desk.wait_log("monitor-window: kind=1 cell=0 editor=0 ok=1", mark)
        go_next = desk.grab("playbacks-go-next-cue").convert("RGB")
        assert changed(selected, go_next, playback_roi), "Go+ did not change actual cue row"
        mark = len(desk.logs())
        click_at(playback_button(pb_frame, 0))
        desk.wait_log("monitor-window: kind=1 cell=0 editor=0 ok=1", mark)
        go_previous = desk.grab("playbacks-go-back-cue").convert("RGB")
        assert not changed(selected, go_previous, playback_roi), "Go- did not restore actual prior cue row"
        monitor_title(title_button(pb_frame, "Running Playbacks", 3),1)
        mark = len(desk.logs())
        click_at(row_point(pb_frame, "Running Playbacks", 0))
        desk.wait_log("shown=Off Sequence 12 shown_ok=1", mark)
        remaining = await_capture("playback-sequence-12-off-23-still-active",lambda img: 0 < pixel_count(img, playback_roi, (98, 96, 0)) < pixel_count(playback, playback_roi, (98, 96, 0)))
        assert 0 < pixel_count(remaining, playback_roi, (98, 96, 0)) < pixel_count(playback, playback_roi, (98, 96, 0))

        # Local runtime effects are intentionally not native Pool/Executor
        # effect playback. Follow Selection refuses a partial stop rather than
        # touching unrelated fixtures. Off stops the exact chosen definition
        # and leaves both authored definitions in the saved show.
        desk.select_window(1)
        desk.cmd("Effect 4 Fixture 11 Thru 12 Period 2 Base 50 Width 80")
        desk.cmd("Effect 7 Fixture 12 Period 1 Base 40 Width 50")
        desk.cmd("Fixture 11")
        effects_frame = create(6, 3, 3, "Running Effects")
        effects_roi = monitor_body(effects_frame)
        effects = desk.grab("effects-two-local-active").convert("RGB")
        assert pixel_count(effects, effects_roi, (81, 52, 89)) > 1000
        monitor_title(title_button(effects_frame, "Running Effects", 0),2)
        mark = len(desk.logs())
        click_at(local_all_off(effects_frame))
        desk.wait_log("shown=Follow Selection: partial local effect Stop is unsupported; no effect changed shown_ok=0", mark)
        monitor_title(title_button(effects_frame, "Running Effects", 0),2)
        monitor_title(title_button(effects_frame, "Running Effects", 3),2)
        mark = len(desk.logs())
        click_at(row_point(effects_frame, "Running Effects", 0))
        desk.wait_log("shown=Stopped 1 effect(s); definitions retained shown_ok=1", mark)
        one_effect = await_capture("effects-one-local-active",lambda img: 0 < pixel_count(img, effects_roi, (81, 52, 89)) < pixel_count(effects, effects_roi, (81, 52, 89)))
        assert 0 < pixel_count(one_effect, effects_roi, (81, 52, 89)) < pixel_count(effects, effects_roi, (81, 52, 89))
        saved = verify_note_save("monitors-result.show", expected)
        effect_defs = {int(n): tail for n, tail in re.findall(r"^effect (\d+) (.+)$", saved.read_text(), re.M)}
        assert set(effect_defs) == {4, 7}
        assert "running=0" in effect_defs[4] and "running=0" not in effect_defs[7]
        # Restart and actually load the own show. Layout and monitor settings
        # must not silently revert to newly-created defaults. Clock stays in
        # Timer mode; stopped effect definition is not restarted by Load.
        desk.wait_log("working-layout: save ok=1")
        no_output()
        desk.restart()
        desk.wait_log("working-layout: restored six screens")
        desk.cmd("Load monitors-result.show")
        desk.screen(4)
        after_load = await_capture("clock-timer-mode-restored",lambda img:pixel_count(img, clock_roi, (129, 121, 255)) > 300)
        assert pixel_count(after_load, clock_roi, (129, 121, 255)) > 300
        desk.screen(6)
        effects_load = await_capture("effects-restored-active-state",lambda img:0 < pixel_count(img, effects_roi, (81, 52, 89)) < pixel_count(effects, effects_roi, (81, 52, 89)))
        assert pixel_count(effects_load, effects_roi, (81, 52, 89)) > 0
        assert pixel_count(effects_load, effects_roi, (81, 52, 89)) < pixel_count(effects, effects_roi, (81, 52, 89))
        after = verify_note_save("monitors-roundtrip.show", expected)
        assert "running=0" in next(line for line in after.read_text().splitlines() if line.startswith("effect 4 "))
        no_output()
        assert hashlib.sha256(elf.read_bytes()).hexdigest() == digest
        result = {
            "sha256": digest, "ordinary_no_args": True, "real_x11_menu": True,
            "sequence_info_cue_notes": True, "info_sequence_and_current_cue": True,
            "named_view_monitor_settings": True, "idle_system_clock": True,
            "timecode_unavailable": True, "timer_start_pause_reset": True,
            "running_playback_independent_action": True,
            "local_effect_stop_preserves_definition": True, "partial_selection_refusal": True,
            "own_show_profile_roundtrip": True, "no_physical_output":True, "arch_xvfb": args.arch_native_server,
        }
        (root / "results.json").write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result, indent=2), flush=True)
    finally:
        desk.close()


if __name__ == "__main__":
    main()
