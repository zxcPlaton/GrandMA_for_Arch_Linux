# Native Stage 3D preview

An independent, interactive perspective preview integrated into the existing Stage
View. It uses the same native Console patch, programmer, playback, defaults and
effective in-memory DMX frames as the rest of the application. No Wine, MA3D,
external 3D process, network or GPU extension is required; the CPU renderer
uses the native pixel Surface. It is intentionally a **simulation/preview**,
not asserted photometric or visual parity with MA3D.

## Open and navigate

- Load a copy of a show, or start with `gma2-port --new`.
- Open Stage View from the window picker, or type `Window 1 Stage` and Please.
- Click the second toolbar's **3D** button (**Plan** returns to plan view). **Orbit**, **Pan**, mouse
  drag, wheel/+/−, and **Fit** manipulate the actual perspective camera.
  Click a fixture proxy to select its real patch owner in the programmer.
  **Decor** toggles imported static scenery (hidden by default); the stage grid,
  fixture placement, light and original show are preserved. **Fit** uses only
  the currently visible geometry and fixtures.
- Plan mode remains available and retains the original measured Stage bar.
  For a wider Stage View, close other windows (e.g. `Window 2 Empty` through
  `Window 6 Empty`) then select Stage. The native preview is disabled while
  an actual Art-Net/sACN output sink is active; a synchronous software preview
  must not jeopardize output timing before that combination is verified.

## Placement

The shown XYZ positions are from guarded native decoding where supported,
explicit operator-authored positions, or visibly distinguished automatic layout.
Use an existing **Fixture ID** (not a guessed internal array index):

```text
StagePosition Fixture 1 X -2.5 Y 1 Z 5 Yaw 30 Pitch 14
StagePosition Fixture 1 Auto
```

Coordinates are metres, Z up; pitch 0 points down in this preview convention,
yaw rotates its tilt plane. `Auto` removes an explicit/native placement and
returns to the preview layout. Own `.show` stores placement and native_xyz
provenance; a fixture address move retains placement, unpatch removes it.
The original `.show.gz` writer refuses unsupported placement changes instead
of silently dropping or corrupting them. Always use copies.

Caption: **Native** = guarded XYZ from the loaded show, **Manual** = operator
position, **Auto** = layout only, **Unk** = no reliable emitting DMX mapping,
**Omit/Beam** = bounded preview resource limits. Fixture bodies are generic
proxies, not recovered device meshes. Auto fixtures have distinct proxy colors.

## What the show format actually stores

Static scenery (class 57) uses a length-prefixed name, shared transform fields,
and a model reference. Class 55 provides validated triangle meshes. Native
SubFixture positions are stored separately (class 59): the validated
name-relative XYZ and link ID refer to structural SubFixture identities. A
class-45 fixture may contain a bounded inline class-46 record or explicit
class-46 children. The importer validates class, endpoints, payload length,
repeated internal id, finite XYZ and a unique link on both sides. A fixture with
distinct multiple subfixture positions is not flattened into an invented
single placement. It is not keyed to a particular name, count, model or set of
IDs from one show. Synthetic tests vary name length, identity, record order,
null/truncated/conflicting data and non-unit scale. Unknown layouts fall back to
Auto rather than guessing.

Native XYZ is not proof of a beam's exact orientation. The renderer uses known
Pan/Tilt DMX, available declared simple natural ranges, or a visibly approximate
preview convention where the physical calibration is unknown. Light color and
intensity use actual effective DMX (including supported native defaults and
GM), with additive color approximation; unmapped lights remain proxies.
The camera and lights use no private show data in the shipped package.

Rendering includes perspective clipping, reciprocal depth for solid scenery,
a stage reference grid, generic fixture proxy bodies, soft additive beam
cones and elliptical floor pools. Busy wide scenes adapt rendering resolution;
limits are visible. No complete texture/material/wheel/gobo/fixture model,
actual orientation, calibrated photometry or arbitrary MA multi-instance
semantics is claimed. Physical lighting output remains separately unverified.

See [scene integration details](stage-3d-scene.md) and the regression tests
`stage-3d-render`, `stage-3d-live-scene`, `native-stage-positions`,
`stage-3d-entrypoint`, plus the live X11 camera workflow.

## Native saved Stage views (v1.40.0)

A validated default camera in the selected native User Profile now restores a
white perspective wireframe using actual linked scene meshes and native
fixture positions. This mode does not draw guessed fixture positions, floor
pools or beam cones. If an imported camera collection lacks a valid default,
the UI explicitly indicates a fitted camera. When no camera is supplied,
the legacy native Plan path remains. Independent profile-camera structure
was checked in two native versions; exact vendor projection, FOV axis,
per-window overrides and photometric parity still need controlled comparison.
The port's own 3D preview remains available. See
[native camera evidence and limits](native-stage-camera-evidence.md).
