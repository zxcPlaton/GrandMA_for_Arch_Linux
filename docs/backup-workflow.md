# Backup: independent show workflow

The VM report reproduced a click on the physical virtual Backup key inserting
`Backup ` into the command buffer. The key is now an immediate screen action:
one mouse click opens the Backup modal while preserving any unfinished prompt.
The same BackupWindow is available from the Setup bar when that path is open.

The documented evidence in `evidence/ab-function-test.md` §52 and recheck
states that original Backup exposes Current Show, Load Show and a separate
"Do not save" confirmation. No original save/edit was performed and the native
Backup screenshot itself is not in this checkout. This modal is therefore
a **functional independent reconstruction**, not exact original layout or
configuration import.

- **New Show**: confirms discarding current changes, then resets authored
  pools, patch, cues, effects, macros, timers, selection and playback to an
  empty independent show with a new bank. The physical grand master and
  configured output connection remain unchanged, as in the existing Load
  reset. Launch with `gma2-port --new` or `gma2-port`.
- **Save Show**: choose a directory/filename through the path field, directory
  list, Up folder, keyboard or scroll. Existing targets require a separate
  Overwrite click; the existing Console writer still validates and atomically
  replaces the target. For a new independent show choose `.show`; a native
  `.show.gz` cannot be created without a native source, and unsupported
  native modifications remain refused. The model displays the actual result.
- **Load Show**: choose a file from the list or enter its exact path, including
  spaces. Confirm "Do not save" to replace current changes, or cancel and save
  first. Load uses the existing transactional loader; a failure leaves the
  previous session and dialog available. Successful Load/New refreshes the
  displayed show data. No hidden save or output is performed.
- Escape/Cancel returns without mutation; Enter submits an editable path but
  never confirms an overwrite or destructive show switch. The modal consumes
  pointer and keyboard events so the underlying windows cannot act on them.

The file list is deliberately restricted to regular show files and directories;
paths with any extension may be typed, with the Console deciding the format.
Network configuration, import selection, autosave, USB/storage browser tabs,
original Backup cosmetics and native creation/export remain outside this
workflow.

## Checks

`backup-tests`: actual button geometry, path with spaces, independent Save,
overwrite cancellation, New cancellation and reset, native creation refusal,
missing/malformed Load refusal, successful Load and Go with real DMX byte 128.
The physical Backup key is checked as an immediate Screen action.

Optional real X11 probe:
`
python3 tests/live_backup_acceptance.py /path/to/gma2-port /path/to/Xvfb /new/private/output
`
In isolated environments that block UNIX sockets only, the pre-existing
authenticated loopback driver additionally accepts `--tcp-loopback`.
No physical lighting output flags are passed. Screenshots, logs and show files
are written only to the supplied new test directory.

The actual relinked X11 executable passed this optional probe using the reported
right-side key center (1045,57). Starting from `--new`, pending "Channel 9" remained
unchanged; Save wrote Untitled.show, Load selected a synthetic own-format show
from the directory list, Save wrote a path containing a space, New reset the
model, Save produced an empty show, and Load/Save restored the same cue/patch
projection. The private screenshot demonstrates the visible Backup modal.
