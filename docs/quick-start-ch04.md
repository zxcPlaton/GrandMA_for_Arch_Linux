# MA2 3.9 quick-start chapter 04: command behavior

Primary references:

- [Quick-start: controlling dimmers/channels](https://help2.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_04_control_dimmers_or_channels.html)
- [Channel/fixture identity and default keyword](https://help2.malighting.com/grandMA2/en/help/key_patch_what_are_channel_fixture.html)
- [At key](https://help2.malighting.com/grandMA2/en/help/key_key_at.html)
- [Dot key](https://help2.malighting.com/grandMA2/en/help/key_key_dot.html)

The numeric selector defaults to Channel and accepts an explicit Fixture/Channel keyword or
the caller's prompt context. The same selection parser supports Thru, +, and subtraction
for these two kinds. A fully excluded selection cannot fall through to the current
selection. Normal (double At) uses the documented factory default of 100%; the configurable
original user setting is not implemented. Double dot becomes Zero rather than a fractional
object address. Relative values accept separated +/- keys.

Clear has three observable states: deselection, deactivation for recording while retaining
programmer levels on output, and removal. Active-only values feed Store/Update; the
programmer's output accessors merge inactive and active values. Editing a parameter again
reactivates only that parameter. Off removes the addressed active and inactive entries.
These semantics apply to dimmers, raw channels and attributes.

**Boundary:** explicitly authored wizard Channel IDs now address logical devices on
any patched universe (see [logical-channel-ids.md](logical-channel-ids.md)). Old/native
show records lack the mapping marker and retain their legacy raw U1 behavior. Do not
claim equivalent Channel operation for native shows whose ID and DMX address differ.
Actual prompt context and automatic second-key submission must be wired by the desk UI.
No vendor runtime, external output or original user-profile settings were used to validate
this implementation.
