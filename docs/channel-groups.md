# Ordered Fixture and Channel groups

The programmer's group model now captures both the ordered selection and
its namespace. This supports Quick Start Guide section 05:
https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_05_groups.html

- `group_members(n)` returns ordered members; `group_kind(n)` returns
  Fixture, Channel or None. Legacy `group_fixtures(n)` is deliberately
  Fixture-only, so callers cannot accidentally send a Channel group to the
  fixture namespace. Pool UI should dispatch `Group N`, not construct
  a `Fixture ...` command.
- Legacy Channel groups contain U1 raw IDs 1..512. Newly authored logical
  Channel selections resolve to stable internal fixture identities; therefore
  the same group model stores them as fixture groups rather than reinterpreting
  a persisted raw Channel group. See [logical-channel-ids.md](logical-channel-ids.md).
- `Group a+b` and `Group a+b At v` preserve selection order, deduplicate
  first occurrence, and use the exact same namespace as direct selection.
  Mixed Channel/Fixture groups refuse atomically: a single programmer
  selection cannot represent both yet.
- Labels and copy/move preserve the group type. Delete removes the group
  and label. Clear only releases programmer selection/levels.
- Port-format `group N ...` remains a fixture group, as before. New
  `cgroup N ...` is an explicit Channel group; older readers fail on
  unknown records rather than silently changing the meaning. New readers
  reject invalid Channel IDs and duplicates in the group record namespace,
  then commit the show only after validation.
- Native-decoded groups keep their established Fixture-only representation
  (no guessed native group metadata). Native Save detects changed group
  namespace in addition to membership/label differences. The Console
  batch patch/unpatch guards treat Channel-group members as absolute U1
  references, not fixture IDs.

Synthetic tests exercise actual Console raw DMX output, multiple group
selection, mixed refusal, copy/label/delete, own-format roundtrip and old
fixture-only group files. No device output.
