# Native Stage: camera and wireframe evidence

## Evidence and operator behavior

The original console's [Stage documentation](https://help2.malighting.com/grandMA2/en/help/key_patch_stage.html)
and [3D stage overview](https://help2.malighting.com/grandMA2/en/help/key_patch_what_is_3d_stage.html)
describe a wireframe stage and a single direction/intensity/color indicator for
fixture light, not a fully shaded optical simulation. The [coordinate system](https://help2.malighting.com/grandMA2/en/help/ma_3d/key_coordinate-system.html)
and [XYZ topic](https://help2.malighting.com/grandMA2/en/help/key_xyz.html) establish
a ground XY plane with Z height. The original Stage can select default or other
profile cameras. The [camera pool documentation](https://help2.malighting.com/grandMA2/en/help/key_patch_camera.html)
and its [sheet illustration](https://help2.malighting.com/grandMA2/img/window_camera-pool_sheet_v3-2.png)
show XYZ, rotation and FOV, including the default Front camera. The [MA 3D camera menu](https://help2.malighting.com/grandMA2/en/help/ma_3d/key_menubarview.html)
lists nine standard perspective cameras (Front through Top) followed by three
2D views. This is separate from the port's existing independent shaded preview.

## Serialized camera grammar

The previously recovered [registry](../evidence/show-registry.tsv) and
[property schema](../evidence/property-schema.tsv) name class 60 `DB_3D_CAMERAS`
with `DefaultCamera`, and class 61 `DB_3D_CAMERA` with name, XYZ position,
Rotation, FOV, camera type and Step Through. Runtime property offsets do not
establish file offsets. Two distinct authorized native 3.9.63.11 show copies
were read without executing the original program or modifying the data.
No content, names, model assets, frames, or private coordinates are in this note.

For both copies the class-117 user-profile children at zero-based slot 15
contain the class-60 camera collection, with exact endpoints. In class 60,
body +24 is the zero-based selected default slot candidate and +28 the exact
sparse positional child-array count. All six profiles in each copy resolve a
nonempty class-61 perspective camera at this index, including a nonzero index
in a sparse pool. This corresponds to the named `DefaultCamera` property, but
is not an independently driven test changing only the selected-camera slot.

Class 61 body (little-endian; only within the validated modern-version gate):

| Offset | Serialized field |
|---|---|
| +40 | Name byte length, u32. |
| +44 | Name bytes; let `n` be its length. |
| +44+n | Three float32 position coordinates. |
| +56+n | Four float64 quaternion components. |
| +88+n | float32 FOV scalar in radians. |
| +92+n | u32 camera type. |
| end | Body length exactly `116+n`. Remaining tail not interpreted. |

All 676 class-61 records in **each** distinct input satisfy this exact size,
finite bounded position, unit quaternion and plausible radian FOV. Inline
Stage widget records (15 in one input, 13 in the other) use origin plus
identity quaternion. They are *not* usable independent viewpoints. In each
input, 67 non-degenerate camera-pool records of perspective types 0–8 have
rotated local +Y pointing broadly toward the stage origin (cosine > 0.5 in all
67, median > 0.98 for each sample). Other candidate axis/sign and transpose
conventions did not match the first sample. Named standard cameras corroborate
the type ordering shown in the public reference. This supports quaternion
order w,x,y,z, forward local +Y, right +X, up +Z. This does not prove arbitrary
rotation conventions for unrelated object classes.

`decode_native_stage_camera` accepts only validated exact body length,
finite bounded XYZ, unit quaternion, FOV in a conservative positive radian
range and perspective type 0–8. It rejects the inline origin/identity
placeholder, orthographic types 9–11 and malformed data. It preserves eye and
orientation by constructing target/pivot, yaw, pitch and roll. The renderer
uses an explicit vertical-FOV projection convention; the original viewport's
FOV axis/aspect handling is not independently established. The position and
rotation are from the file rather than a fitted aesthetic approximation.
If the native camera cannot be decoded, the profile importer may expose a
separately labeled fitted perspective or retain the Plan mode rather than
claiming the saved camera was restored. Profile default restore does *not*
prove correct per-window local override, Link Selected, or active camera
fixture/controller semantics.

## Rendering and acceptance

The wireframe path reuses the bounded perspective projection and decoded class-55
mesh vertices/indices with existing class-57 position and uniform scale. It
renders mesh edges white on black, without the fabricated reference floor or
a shaded beam cone. Fixture symbols are generic wireframe proxies only for
known placement (native or operator-authored); preview-only automatic layout
is omitted and cannot be picked in this mode. Supported light values affect a
single colored direction line. Static scene hierarchy/rotation, arbitrary
fixture optics, exact original window stylings and all original camera settings
are not established. Mesh and line work budgets remain enforced; no real
lighting output is enabled by this renderer.

Independent synthetic tests check variable-length camera data, malformed/invalid
quaternions and orthographic refusal, real projected coordinates, yaw, roll,
exact top perspective, pixel clip, wireframe triangle interior and exclusion of
unpositioned proxies. Existing shaded-preview regressions also run. A separate
read-only renderer probe on both authorized copies confirmed 13 positioned
scene objects, 12 linked real meshes, six profile camera collections and six
visible default-camera wireframes on each input. Neither original changed;
no private frame or raw content was exported. These are geometry and camera
checks; live operator Load, View recall and persistence belong to integration
acceptance, and these results are not a claim of pixel-exact original parity.
