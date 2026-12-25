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

- **Internal → New Show**: type a file name, choose which supported sections
  to clear, and click **Please**. **Check All** selects both supported areas:
  authored show data (patch, pools, cues, effects) and the independent desk's
  stored View assignments. A new named, validated own-format `.show` is
  written on Internal disk before changing the running desk. A name collision
  with another own-format show requires a separate Overwrite click; Cancel
  returns to the editable name. Unrelated files and native containers are
  refused, and a failed write preserves the current desk. Without Clear Show
  Data, an independent show's authored data is cloned; partially imported
  native shows cannot be cloned this way. The fresh desk has no real output
  enabled automatically and the original source is not edited.
- The clear-options dialog follows the control arrangement in
  [guide chapter 1](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_01_create_new_show.html).
  Global/Local/Network settings, Network Protocols and Time Config are not
  independent-show data in this reconstruction: those five controls say
  `n/a` and clicking one explains why. No unsupported settings are
  silently dropped or changed.
- A named own-format show has its own View profile in the user's configuration
  directory. Clearing it when creating a show resets the numbered working screens and their
  stored buttons in the new show, but does not erase the previous or anonymous desk's saved Views. A prior unscoped profile provides backwards-
  compatible defaults for older shows. Files copied to another machine do not
  automatically include this separate per-user profile. New Show uses the
  current show's directory or the portable `shows/` directory when available.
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
