# User fixture library startup and Setup catalog

The independent application loads supported user-supplied MA2 fixture-type
XML profiles without fetching vendor libraries or requiring the original console.
Startup runs before show loading so external profiles can be referenced by an
explicit patch. The registry refuses invalid/conflicting identities and does not
replace a built-in profile.

## Paths

- Portable release: `fixtures/` next to `bin/` (relative to the real Linux
  executable, not the current directory).
- Installed data: `<prefix>/share/gma2port/fixtures/`.
- User data: `$XDG_DATA_HOME/gma2port/fixtures/` or
  `~/.local/share/gma2port/fixtures/` when XDG_DATA_HOME is unset/invalid.
- `gma2-port --fixtures /path/to/fixtures --new` chooses only that directory,
  rather than also importing the defaults. An inaccessible explicit directory is
  refused; a readable directory containing unsupported/broken XML remains usable
  with visible diagnostics. Missing optional default paths are not fatal.

Directory aliases are deduplicated by canonical path. Defaults follow the order
above. The parser scans supported files recursively under its bounded rules,
does not follow symlinks, and reports skipped/rejected files rather than guessing
missing data. Each profile is independently registered, and the full diagnostic
messages are logged on stderr and listed under Setup > Fixture Types > Diagnostics.
No user or vendor profiles are bundled by this change.

## Setup workflow

Open Setup > Patch & Fixture Schedule > Add Fixture and choose a type from the
library/catalog. The list shows manufacturer, model, mode, and **known** DMX span;
built-in and XML types are distinct. Decoded native show definitions are visible
as read-only rows and do not become supported profiles merely by being visible.
Search by manufacturer, name, mode, canonical ID, or source filename, use the
page arrows or mouse wheel to reach the complete list. Clicking an accepted
library type prepares the existing Patch command with a quoted canonical ID,
a suggested unused fixture number and a free start address in the selected
universe. Please applies only the command the operator reviews. Editing a
fixture's Type cell opens the same catalog; an unsupported native type or
incompatible replacement is not silently selected.

For imported profiles the suggested `Footprint` is the minimum known physical
span, not evidence for the entire original fixture mode. Check the real
device/profile documentation and change the address/footprint before confirming
if necessary. Unsupported attributes, native fixture transforms, multi-instance
or multi-module behavior, real fixture hardware compatibility, complete fixture
wizard/import-from-USB flow and original MA2 show-upload semantics are not
claimed. The user-managed XML folder is read-only to this importer.

The quoted command also works without UI selection, e.g.
`Patch Fixture 1 At Universe 1 Address 1 Footprint 3 Type "XML:LAB|SYNTHETIC%20FIXTURE|3"`
for a synthetic registered profile of that identity. The actual generated ID is
shown in browse mode when a catalog row is clicked; display names are not
substituted for the canonical ID.

The offscreen entrypoint accepts `gma2-port-offscreen image.png --fixtures
/path/to/fixtures --new "" "Patch Fixture ..." submit`, using the same startup
path and command backend. The synthetic catalog test exercises quote parsing,
exact known footprint, generated command and free address, row hit-test,
filter and native read-only entry behavior.
