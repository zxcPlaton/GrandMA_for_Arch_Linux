# DMX view metadata and programmer contribution (54aeed5 audit follow-up)

The [MA2 3.9 Sheet Options / Display manual](https://help2.malighting.com/grandMA2/en/help/key_of_sheet_options_display.html)
describes the DMX options: Show IDs uses fixture IDs and names, Show Attributes
uses the attribute for the address, Show Only Selected restricts the universes,
and Programmer Colors uses the Fixture/Channel Sheet color scheme.

The previous renderer passed an empty attribute and zero ID regardless of
the patch. It also checked both a universe-absolute number and the local
channel against the programmer's raw U1 address map, and colored every
address within a staged fixture's footprint as if each physical parameter
were in the programmer.

This change uses one model for the actual patch entry at the current universe
and address. Stored Fixture/Channel IDs and name are read without converting
the internal dense fixture key into a purported original ID. If the patch has
no stored ID/name the view falls back to the real address. An explicit
channel-attribute map has precedence. Known built-in physical/virtual
dimmer mappings and supported profile offsets (including valid coarse/fine
pairs) follow the current output model; unknown or contradictory bindings
are not manufactured. Programmer contribution is resolved per physical
dimmer, attribute byte(s), virtual dimmer's known color channels, or raw
U1 address, rather than by whole footprint. This is a staged manual
contribution indicator, not attribution of the final winning source after
executor priority, effects, and DMX Tester.

Fixture selection uses the internal patch key and its actual universe,
while the port's raw Channel selection uses U1 wire addresses only. The
identity fixture fallback is U1 only. Empty selection leaves the filter off;
filtered views retain the existing universe navigation controls.

This is a data/ownership correction to the existing one-line grid. No column
or geometry changes were made. The original upper metadata line above
the DMX value, once-per-fixture ID header, complete original color schema
and native Channel ID selection semantics remain distinct layout/engine
work; single-line labels here can be truncated to their existing cell.
No original-runtime or hardware equivalence is claimed.

Tests: `dmx-sheet-tests` exercises explicit-map precedence, real IDs/name,
attribute ownership, fine bytes, virtual dimmers, unknown fallbacks and
fixture/raw namespace. `surface-tests` renders the actual DMX window against
a synthetic two-universe Console and checks the pixel cells for real IDs,
attributes, raw U1 versus U2 and specific manual ownership/zero values,
with and without Show Only Selected. No physical or network outputs.
