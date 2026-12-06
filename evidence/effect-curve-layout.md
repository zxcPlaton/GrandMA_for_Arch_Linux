# Effect-form table computation: recovered arithmetic and native component

## Identity and evidence boundary

Target: installed `gma2onpc.exe` 3.9.63.11, SHA-256 `06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924`.
All original-target observations here are static. Neither the EXE nor its effect engine was executed. This is one native computational component, **not** a working programmer/effect playback engine or a completed port.

## Navigation chain

- Retained registry: class 82 `DB_EFFECT_LINE` factory `1402bbf30` -> constructor `1402bbf80`, main vtable `140e15ce0` (`effect-factory-constructors.txt`, `effect-constructors.txt`). Generic DB virtual methods mostly handle object bookkeeping; they are not the waveform engine.
- Form classes: 78 `DB_FORM`, 253 `DB_SUB_FORM`, 254 `DB_SUB_FORM_POINT`. Constructor `1402ca050` initializes the subform from base curve `1402c77d0` and installs vtable `140e0e968` (`effect-form-constructors.txt`, `effect-curve-base.txt`).
- That vtable's +0x328 is `1402ca2e0`. It calls `1402c7900`, which updates the base curve using `140322050`, then computes the sampled subform table (`effect-form-vtables.txt`, `effect-curve-build.txt`).
- `effect-curve-instructions.txt` confirms the actual sampling loop, binary search, separate SSE `MULSS`/`ADDSS` arithmetic and saturation branches. This guards against relying only on decompiler expression formatting.
- `effect-curve-segment-build.txt` retains `140322050`: sorting/control-point mode handling and calls into additional spline solvers. Those control-point-to-polynomial modes are **not implemented** by this component. The native API explicitly accepts already prepared runtime polynomial segments, not showfile records.

## Directly observed computation

`1402ca2e0` writes **8192 binary32 samples**, index 0 through 8191 inclusive, to the table at object +0x14c. For each index it computes `phase = float(index) / 8191.0f`.

Constants independently read from the original PE using its section mapping:

| Virtual address | Raw file offset | Bytes (little endian) | binary32 |
| --- | --- | --- | --- |
| `14107f6d4` | `107e0d4` | `00 f8 ff 45` | 8191 |
| `14107ef4c` | `107d94c` | `00 00 80 3f` | 1 |

Thus the final sample includes phase 1; the divisor is **not 8192**.

The sorted segment-pointer vector is at object +0x118..+0x120. Segment runtime fields used in the original loop are:
- +0x28: segment start coordinate;
- +0x34: constant coefficient;
- +0x38: linear coefficient;
- +0x3c: quadratic coefficient;
- +0x40: cubic coefficient.

These are recovered original runtime offsets, **not a native C++ memory layout or serialized field layout**.

Selection is the last segment whose start is <= phase. Equal starts choose the last equal segment. If no segment precedes the sample:
- Original period word `0xffffffff`: use the first segment with no phase shift. If phase is still before its start, use its constant coefficient.
- Otherwise: use the last segment and add the binary32 period value to phase. This is only the before-first-segment branch, **not a generic modulo/wrapping operation**.
- Empty vector: output zero.

If selected.start <= adjusted phase, let `t = adjusted_phase - selected.start`. Evaluate, with separate binary32 operations:

```text
q = t * cubic + quadratic
l = q * t + linear
value = l * t + constant
```

Otherwise use the constant coefficient. Saturate output below 0 to 0 and above 1 to 1. Original NaN/unordered branches are not used to define accepted native inputs. Original DB dirty flags/notification side effects after table generation are not implemented here.

## Native API and deliberate validation boundary

`include/gma2/effect_curve.hpp`, `src/effect_curve.cpp` implement `build_effect_curve_table` in independent native target `gma2_effects`.

- Input is a span of runtime `EffectCurveSegment` values; no PE, Windows dependency or target execution is involved.
- `std::nullopt` represents the original all-one period sentinel. The ordinary default is period 1.
- Starts must be finite and nondecreasing; coefficients finite; an explicit period finite and positive; configured segment-count limit enforced. These are native hardening rules, not a claim that the original rejects every corresponding malformed input.
- Empty input gives 8192 zeros. Duplicate starts are accepted, selecting the last match.
- IEEE-754 binary32 is required. Target compile options explicitly disable fast-math and FP contraction (`-fno-fast-math -ffp-contract=off`), preserving separate operations in optimized builds.
- Original rounding mode/MXCSR denormal settings were not observed at runtime. No exhaustive bitwise original-versus-native equivalence is claimed.

## Tests and verification

`tests/effect_curve_tests.cpp` covers inclusive identity ramp, saturation, before-first period/hold behavior, non-unit period, constant-before-start behavior, duplicate starts at an exact sample boundary, invalid/nonfinite inputs and segment-count limits. A separate linear-search/long-double reference compares 12 segment sets with period/hold variants over every table sample (196,608 comparisons), avoiding the production binary-search implementation.

Ten exact binary32 cubic vectors were independently generated using JavaScript `Math.fround` after **every** operation, with coefficients `[0.125, -0.75, 2.25, -1.375]`. These are reference arithmetic vectors, **not captured vendor runtime output**. Reproduction for one sample `i`:

```js
const r = Math.fround;
const x = r(i / 8191);
const q = r(r(x * -1.375) + 2.25);
const l = r(r(q * x) - 0.75);
const y = Math.max(0, Math.min(1, r(r(l * x) + 0.125)));
```

Verified on the latest source snapshot, 2026-12-05:
- `native-effect-curve-normal.log`: **7/7** CTest checks passed, including both official demo integration checks.
- `native-effect-curve-sanitize.log`: **7/7**, ASan/UBSan and strict warnings including `-Werror`.
- `native-effect-curve-release.log`: **7/7**, optimized Release build with strict warnings; `file` confirms native x86-64 Linux ELF.
- The first Release attempt exposed GCC 16's `stringop-overflow` diagnostic on the pre-existing root-start test fixture's vector zero-fill. That fixture now appends zero bytes explicitly instead of `resize(size+count)`; diagnostics were not disabled. Failed receipt retained as `native-effect-curve-release-failed.log`. All three configurations were rerun after the fixture change.
- Ghidra successfully compiled/executed the new read-only `VtableOutline.java` and `InstructionsAt.java` helpers. Initial comma-separated vtable-slot arguments were split by the Windows batch launcher and produced script exceptions; those partial reports/logs are retained, and successful probes used individual `table:slot` arguments. Process exit 0 alone was not treated as script success.
- Active host LSP checks were inconclusive; they are not proof of clean source. Native compiler/test receipts are the build verification.

Remaining: point-mode/spline coefficient generation, original-show form extraction, table consumption/interpolation at playback time, phase/rate/width/group/wing/fixture rules, relative/absolute and layer composition, clock synchronization, programmer/Store integration, full UI, save/load, native platform/device backends, original runtime comparisons and real Arch/equipment acceptance. This component does not satisfy those requirements.
