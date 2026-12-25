# Explicit logical Channel IDs in independent shows

The fixture wizard assigns independent public Fixture and Channel IDs, plus a
DMX destination. New wizard entries with nonzero Channel ID carry an explicit
`authored_channel_id` marker. On disk `logical_channel=1` distinguishes those
records from older own-format or native-origin metadata, for which the port's
Channel command formerly meant a raw U1 DMX address. Readers reject duplicate
IDs involving an authored logical mapping or an invalid authoring marker;
older readers refuse the new field instead of silently shifting output.

For a show with any authored logical mapping, direct `Channel N`, numeric
Channel-default selection, `Channel N At value` and `Off Channel N` resolve the
full selector to stable internal fixture keys before editing. A missing ID or
unavailable declared dimmer refuses atomically, rather than silently selecting
raw U1 address N. A moving light with both IDs has one programmer parameter:
`Fixture 101 At 20` and `Channel 111 At +10` edit that same parameter. All existing
fixture controls, relative edits, Clear, groups, Store/Update/cues and physical
mapping thus share the canonical parameter. No code converts stored raw cue
records or legacy raw groups into fixture IDs. `Group N` continues to recall
legacy raw groups exactly; `IfOutput` refuses raw-only selection in a migrated
show to avoid invoking a different logical device. The unpatched Channel Sheet
address also refuses in this mode rather than synthesizing a logical ID from
its DMX address.

The wizard supports single-slot physical Channel-only dimmers on any universe,
including different ID/address. Fixtures with both public IDs can use existing
multi-attribute profiles; direct logical Channel selection requires a resolvable
dimmer. Legacy/native shows without the marker keep raw U1 Channel command
semantics (even if their stored metadata has Channel ID and address differences),
so their prior cue/group meaning is preserved; this is not full original MA2
logical identity support for arbitrary imported/native shows. The original
stable fixture key allocation and strict key-collision refusal remain: distinct
public Fixture/Channel devices whose preferred internal keys collide require a
future independent identity allocation model. Newly authored Channel-only
fixtures can still be addressed by the internal Fixture key, though their
public Fixture ID on the original desk would be absent. Updating an old patch
through a different dialog does not implicitly opt it into logical behavior.

Focused tests cover U2 independent dimmer and moving-light alias, atomic
unknown/collision refusal, ordered group recall, own-format persistent cue
playback and old-format raw groups. All level checks are in-memory DMX frames,
with no external hardware output.
