# Executor navigation: measured correction to v1.41.0 (26 December 2026)

## Problem and reproduction

The published v1.41.0 binary handled the two Executor navigation buttons on
Screen 5/6, but on Command/Screen 2–4 it only wrote an unrelated global
`executor_bank_two` flag. It never selected the full physical bank presentation
for those hosts. A real-cursor Arch/Xvfb diagnostic of the exact published ELF
`39dcb987040c917accd2c0af9627782eeb007ed8bd198339affef440671b6330`
reproduced all eight clicks (two bank keys on each of four hosts): the main
content region was pixel-identical before/after. The same key on Extern5
changed the content, ruling out an unclickable button or a show-specific issue.
An authorized read-only native control likewise reproduced the eight no-op
routes after its genuine profile import. No physical output was enabled.

## Original reference observation

[The onPC details](https://help.malighting.com/grandMA2/en/help/key_onpc_details.html)
separate MultiScreen screen toggles from single-window use; the
[Quick Start](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_qsg_welcome.html)
shows that the Executor key leads to the physical bank. The exact routing
was then tested live on the user's existing onPC 3.9.63.11 session, not inferred
from the manual or imported show. Starting from Command alone, both bank
buttons change the content **inside the clicked HWND** on all six physical
hosts. No new Executor OS window is created. The other bank switches the
presentation; repeating the active key returns the original workspace. The
Command host has no View rail in full-bank mode; hosts 2–6 keep their own
View keys, and their native Screen/Extern navigation remains independent.
Each host's bank lamp is mutually exclusive and local. Screen4/5 hide and
reopen retain their active mode. A Command Overlay remains independent while
bank1→bank2→normal is switched underneath it. All temporary windows from
that observation were closed, returning the original Command; no show,
settings, executors, output or original images were altered/exported.

## Fix

- Use one per-physical-client bank-mode transition (ordinary workspace, bank1,
  bank2); it neither creates a different XID nor changes executor page/sequence.
- Reuse the physical bank renderer for all 6 hosts, with Command's no-View
  width and each numbered/external host's retained View rail. Normal Screen2
  encoder strip / Screen3–4 Mini Executor rows are hidden only while the full
  bank is visible. Screen3 full bank1 must address 1/101 rather than inheriting
  the normal Screen3 miniature bank2 range. All 30 addresses and track/card
  hit targets follow the same geometry as the renderer.
- Keep ordinary working frames, stored Views and normalized layout geometry
  independent of bank presentation, including reflow on an actual window resize
  while a bank is active. Restore the normal workspace without scaling it to
  full-bank geometry, and prevent click-through into hidden sheets or hardware.
- Draw bank lamps from effective mode, not stale `pressed_console_key`. The live
  gate found and fixed the additional yellow-label false positive on repeated
  off. Keep the existing Command Wing state across bank changes/toggle-back;
  its *appearance* is still an approximate opaque Wing, not the measured
  translucent original Overlay or exact overlay-X control.

No new fixture/sequence assignment is synthesized. The scope is navigation,
working layout isolation and genuine supported hit targets; it is not complete
native executor assignment import (the supported native button subset remains
as before), pixel-exact style, full vendor overlay or physical-network output.

## Candidate verification (local only)

Exact release ELF `e285a657c1de31342bad07a5e77c5699715233b8e5e4357d51edd4fe69055ac8`;
`gma2-show` remains `4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb`.
Full Release build and **86/86 CTest PASS**, including expanded screen-switch
and geometry checks covering five viewport sizes, every host and both banks.
No source show/fixture file is checked into this change or portable asset.

In stock Arch userland/Xvfb (isolated test data and no output flags):

- New `live_executor_navigation_acceptance.py`: **87 actual physical bank
  transitions on synthetic input** and **18 on a read-only authorized native
  control after its real profile import**. Each transition retained the actual
  XID, dimensions and focus; three simultaneous different bank modes, exact
  normal body and View-rail pixels after return, resize while bank shown,
  active bank hide/reopen, Command Wing state, local lamps, both groups of
  Page 2 executor titles (real Select on fader/button), full-width Command
  last column with no fabricated rail. Source private control unchanged, no
  private screenshots. Zero output frames. Synthetic manifest SHA-256
  `7604f3f6e51a3c54d95754d168ed83ee277685f727883ca4bc7b19eb3553fce0`.
- **17/17** previous integrated GUI groups PASS, exact ELF, frozen test
  source hashes and production tracked state unchanged. Additional separate
  numbered workspace/Command Wing/Store-Recall gate PASS. Existing factory,
  physical executor, release-view, native-profile and original simultaneous
  multiwindow gates **5/5 PASS**. Integrated manifest SHA-256
  `4090d7a29a7ec9be5eba456e4153e84c63c46212583e26e25e230e81888196cc`.
- The portable asset `gma2port-v1.41.1-candidate-linux-x86_64.tar.gz` has only
  the two tested ELF files, INSTALL, LICENSE, fixtures/README and shows/README.
  1,889,520 bytes; SHA-256
  `57ae07f61479232720c7458f58f39c4350eab28b6faec102e8292c12d0a3dac0`.
  The full release-view GUI gate was repeated from this exact **extracted
  archive** in a fresh Arch Xvfb session and PASS (no-args launch,
  Stage↔Plan, real View Store/Clear/Recall, other screens unchanged, rename,
  thumbnail, restart). Manifest SHA-256
  `9f9eabec292127488a1ea63836ed24bb05f36d0610d928ad8ee33865011fa0c3`.

- Independent final check on the owner's existing Windows WSL2 Arch distro:
  the same candidate archive and ELF were materialized privately, and run in
  a dedicated authenticated Xvfb with no output flags. The **exact current
  local native show** (not the older similarly named cloud control) was safely
  copied read-only *within* that computer. Default `--open` plus actual
  native profile selection imported 314 cues, 170 fixtures and 30 presets;
  four known nonrepresentable/ambiguous native blocks were refused as before.
  **24 real bank toggles on all six native clients PASS**, same XID/dimensions,
  exact normal workspace restoration after repeat, five View rails and other
  hosts pixel-identical, simultaneous independent modes, numeric bank header
  difference. No saved private images or show transfer. Source/current copy,
  older original and backup hashes/stats, installed ELF, system launcher and
  preexisting processes unchanged; owned Xvfb and test app closed. Zero
  output frames and zero candidate UDP sockets. This is a local acceptance,
  not an installation update.

No new public push/tag/release or update of the user's installed version is
implied by this local candidate. Full vendor parity and physical outputs
remain outside the verification.
