# Command Overlay: measured correction to v1.41.1 (26 December 2026)

## Problem and reference

Previously Command Overlay on the Command host selected a replacement screen
(`ScreenView::Overlay`), hiding the actual console. The numbered hosts drew a
different opaque hardware wing over the ordinary workspace. Real X11 clicks
on the exact v1.41.1 binary demonstrated the former screen transition and the
latter opacity: across two distinct underlying workspaces, the large wing
region had zero differing pixels. These were rendering/routing defects, not
specific to a loaded show.

The original onPC 3.9.63.11 was then observed live through all six physical
hosts, using the existing untouched session and the user's previously supplied
reference measurements. Command Overlay is an in-client, translucent command
panel, **not** an additional OS window or a different working layout. The
Command/Screen 2–6 hosts can independently open/close it. The nav button and
panel X both close it, while switching between the two full Executor banks or
back to the ordinary workspace leaves it visible. Hiding/reopening a physical
screen retains its open panel. Dragging its title moves the whole panel within
the entire client, including over the nav rail; explicit close and reopen
return to the default anchor. An empty Escape (physical keyboard or overlay
key) does not dismiss the panel. Clicking its teal command field focuses the
shared command input, not a second programmer.

Measured panel positions are given in client rather than outer-window
coordinates; the original Windows titlebar/taskbar are not drawn by this app.

| Original outer window | Client height | Panel width × height | Panel x, y (client) |
|---|---:|---:|---:|
| Command / Screen 2, 1920 × 1140 | 1111 | approx. 867 × 916 | 910, 195 |
| Screen 3, 1692 × 1040 | 1001 | approx. 780 × 824 | 820, 175 |
| Screen 4, 1350 × 830 | 791 | approx. 616 × 650 | 648, 139 |
| Screen 5 / 6, 1278 × 830 | 789 | approx. 616 × 650 | 577, 139 |

Main reference geometry uses the logical 616 × 649 panel. The scale follows
client height, default position is bottom-right before the nav gutter,
and resize retains the state/clamped placement. The title is blue, body and
keys translucent, command field teal, hardware tiles dark with ochre edges.
The original Overlay nav label is grey even when open. No original screenshot,
show, executable, fixture library or asset is bundled or committed. The source
session was restored after the observations without changing its show or output.

## Implementation

- One height-scaled geometry table provides drawing and hit testing of all 73
  existing shared hardware keys and four numbered user keys. The hardware
  arrays reuse the original port's command dispatcher; no independent model,
  fake fixture state, or new executor/output assignment was introduced.
- Draw a composited panel over the current workspace/Executor presentation,
  with visible underlying pixels even through its dark keys. The approximation
  uses a fixed composite alpha of 194/255. No popover clipping depending on the
  underlying bank and no click-through to covered sheets, executors or nav keys.
  Uncovered workspace and nav remain reachable. Modal dialogs have precedence;
  Sheet Options temporarily supersedes the overlay and Backup opens its own
  existing modal. X and nav toggle the actual local panel, and the header
  drag clamps to the whole client rather than to the left workspace.
- The shared command text/caret, pending operator verbs, fixture selection and
  programmer remain common to all hosts. The overlay invokes the same actual
  operation as its ordinary hardware counterpart. Escape with pending input
  cancels the command text; empty Escape does not clear programmer or close the
  panel. The user can explicitly Clear instead.
- Keep six physical client panel states and placements distinct from executor
  bank mode, saved Views, working window geometry, and native import. Store View
  captures the underlying ordinary workspace, not a temporary panel or bank.
- This fixes the presentation and actual supported command routes. Unsupported
  U1–U4 and the extra command-status menu are refused by name. Other keys keep
  the existing dispatcher's supported/refused semantics; full native Effects,
  MA Tricks, user macros/features, timing and physical hardware equivalence
  are not implied by their drawn labels. Exact typography, colors/alpha ramps,
  every modal interaction, and Windows OS chrome are not claimed pixel-exact.

## Verification

Exact Release ELF:
`ce53c834aa9b384dfd8b833d572bd8d624168a57a447db2e7914f902dbe3ff9d`;
`gma2-show` remains
`4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb`.
Fresh full build, no outstanding Ninja work, **86/86 CTest PASS**. Geometry
unit tests cover the six host kinds at six viewport sizes, every supported
key's hit center, drag clamping and transparency. At the 1280 × 800
verification viewport all 73 production key centers matched the independent
measurement-based GUI test coordinates exactly. The panel was x587/y142,
625 × 658 on Command/Screen 2–4 and x583/y142 on Extern 1/2. Pixel comparison
across every synthetic host showed all 612,750 pixels outside the anchored
panel unchanged. The gray base #1A1A1A composite approximated the measured
#393939 body. The project's own stroke font and small status symbols differ
from the original raster rendering.

Stock Arch userland/Xvfb with exact frozen ELF and isolated test homes:

- **6/6 separate canonical groups PASS:** factory no-argument / New / profile
  persistence, physical executor domains, release View Store/Recall, native
  profile/window import (synthetic fixtures), original six-client multiwindow
  routing, and numbered chrome. Test sources remained frozen; no physical
  output was enabled.
- **87 synthetic bank transitions PASS** in the updated live executor
  navigation suite, including actual visible translucent overlay state, local
  lamp behavior, Page 2 executor titles, and no new OS window.
- New overlay gate against a read-only authorized native control: **26 local
  open/close/Escape/hide events and 18 actual bank transitions**, same six
  XIDs, with unchanged source digest, zero output frames and zero private
  captures. The exact local operator file was also independently tested on
  the user's existing Arch WSL installation, but only through extraction of
  the release-ready archive in a dedicated temporary authenticated Xvfb
  display. The ordinary `--open` profile chooser and import worked; existing
  unsupported import cases remained refused. Six-host behavior, 18 same-host
  bank changes, 14 restored work/title regions, 30 unchanged sibling checks,
  simultaneous local panels, drag/resize/hide/reopen, real physical Fixture,
  Channel, At, Please, Full, Clear, shared input, Escape, unsupported U1,
  and actual DMX monitor pixel changes on strictly synthetic fixtures passed.
  The gate synchronized to the actual post-command simulator tick; an
  immediate screenshot before that tick can legitimately precede its DMX
  monitor cache. Output frames = 0, UDP socket count = 0. Installed binaries,
  operator source and backups, and preexisting process identities were
  unchanged. Owned Xvfb/apps ended, the temporary source copy and logs were
  removed, and no private screenshot was saved or transferred. This was not
  an update or restart of the operator's active application.
- New full synthetic overlay acceptance: **63 recorded events PASS**, all
  actual XTest clicks/key presses, same six XIDs and dimensions. Observed
  transparency through both backdrop and key face compared to genuinely
  different underlays. Real Store from Overlay while the full bank was active
  saved exactly the underlying Stage's independently sampled RGB565 thumbnail
  (36 × 20), not the temporary presentation. Covered Group/other nav hit
  targets do not click through; uncovered targets remain interactive. The
  actual Patch wizard created separate fixture/channel IDs 1/2 at DMX addresses
  21/22. Fixture 42%, Full 100%, Channel 25%, Group 30%, Store Cue, three
  Clear stages and a pending command completed from a different host were
  independently verified by actual inactive DMX-sheet cell pixels and saved
  show data. Input Escape did not change programmer output. Real drag,
  hide/reopen, responsive resize, X reset, independent simultaneous panels and
  bank switching all passed. Zero output frames. Synthetic manifest SHA-256
  `fa24dd2a76c557258e763d280f31abf5ea06656d988185258fd55f06d170eb43`.
- **17/17** previous integrated ordinary GUI groups PASS. Exact frozen ELF,
  frozen test sources and tracked production state unchanged throughout.
  The tests that previously used the approximate wing now use the measured
  overlay hit targets; their previous real backend assertions remain intact.
  Integrated manifest SHA-256
  `a17e5d4eef94e03b56cb5378a16409aeded4063b5c4b441eb045f73430900f8a`.

## Portable asset

The release-ready `gma2port-v1.41.2-linux-x86_64.tar.gz` is 1,896,154 bytes,
SHA-256 `385208cf9ff83326b7e47f15a39fcbdd9236a9685705dd1de293172b00231aa3`.
The tar and its two ELF hashes were audited against the explicit six-file
allowlist. The exact archive was used by the local isolated WSL gate. No
operator show, fixture XML, original screenshot, vendor file, private logs,
or credentials are included in the archive or new tracked paths.
