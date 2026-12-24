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
No user or vendor profiles are bundled by this change. The original MA2
FixtureType library is `gma2/library/`: operators may pass that folder with
`--fixtures` or copy plain type XML into the port's own fixtures folder.
XML for individual Fixture exports is inspected separately as a source reference,
not registered, not automatically patched. HTML/XSL/CSS reports are not type
definitions. Packed XMLP requires a plain XML export.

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
if necessary. Browse mode (Setup > Fixture Types) opens the selected profile's read-only
channel detail: physical offsets, default raw values, function ranges and sets.
Unsupported transforms, multi-instance or multi-module behavior, full native
natural/physical programming, real hardware compatibility, full fixture wizard/
import-from-USB flow and original MA2 show-upload semantics are not claimed. The user-managed XML folder is read-only to this importer.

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

## Reservation and scan-status follow-up

Re-selecting the same registered profile (canonical ID matched case-insensitively)
keeps the existing physical reservation even if the known XML span is smaller.
The prepared command explicitly retains the imported fixture's larger footprint
and omits the redundant Type token so the stored spelling/explicit mappings
remain unchanged. A genuine type replacement uses the new known span and, if
the current start address cannot accommodate it, proposes a first fitting span
without overlapping another patch. The response names both the old and new
footprint and any proposed address change; the operator still reviews and presses
Please. Existing Console validation may refuse a move or replacement that
would reinterpret active/stored attributes or raw channels.

The diagnostics catalog also lists each scanned/default library location,
the number registered, and the number of diagnostics. A repeated identical
profile ID leaves the previous definition and provenance unchanged and now
reports that fact; conflicting definitions are refused rather than overwritten.
A fatal root/enumeration/resource scan failure refuses an explicitly supplied
`--fixtures` path (nonzero exit) and registers nothing from that root; a failed
implicit/default directory is visible but does not stop scanning other valid
roots. Bad individual files still skip with a diagnostic.
