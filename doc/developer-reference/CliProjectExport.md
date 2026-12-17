# CLI project export

The native-gradient fork supports `--export-3mf` without starting the GUI.
Saved projects retain their models, plate assignments, material bindings,
modifiers, paint and native gradient controls through repeated CLI reloads.
The combined `--slice 1 --export-3mf` path is checked separately.

Three defects prevented this workflow:

- Static enum vectors copied their values without the definition's name table.
  Full-default JSON serialization crashed at `cooling_slowdown_logic`.
  Static-cache initialization now binds the table before cloning or saving.
- Offscreen thumbnails accessed GUI camera preferences and the GUI shader
  manager. Camera preference lookup now tolerates an absent GUI, and explicit
  shader overloads carry the offscreen shader through normal, LOD and painted
  mesh rendering. Existing GUI convenience methods remain available.
- A standard 3MF without native plate metadata exported meshes with an empty
  plate declaration. The CLI now reconstructs membership from build items when
  plate metadata is absent. It does this before slicing or export.

The JSON regression test enumerates every full-default option, saves each in
isolation and saves the complete configuration. The existing material test now
saves the entire configuration through two reload rounds and slices the result.
The configuration and native regression selection passes 72 cases with 24,632
assertions using `--order rand --warn NoAssertions --rng-seed 0xBEEF`.

The independent actual-file runner lives in the companion YAB repository at
`tools/check-cli-project-roundtrip.py`. It checks archive integrity, plate
membership, world geometry, material identities, local settings, paint trees,
curve controls, height ranges, selected profile settings and PNG thumbnails.
It slices each original and both saved projects. A separate fixture selects
nondefault flow and cooling enum names and a nullable Z-hop entry.

Nine actual 3MF projects pass two export/reload rounds each, including shared
materials, feature selectors, mixed enum profiles, nested modifiers, height
ranges, painted/fuzzy parts and the 81,686-triangle parrot. Two cases also pass
with `--slice 1 --export-3mf`. The acceptance run records 22 exported projects,
33 standalone source/reload slices and four sliced exports. All saved preview
images are nonblank. The maximum observed coordinate error is 0.0000025 mm.

Native meshes use float coordinates. The CLI runner explicitly allows at most
0.00001 mm of coordinate error and bed-placement drift. The existing converter
oracle retains its 0.000001 mm default. Negative controls reject changes larger
than the CLI allowance. This is a measured corpus bound, not a guarantee for
arbitrarily large coordinates.

See the [companion acceptance guide](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/snapmaker-cli-export.md)
for inputs, commands, runtime fingerprints and actual-file results. The checks
run on Windows with an offscreen OpenGL context. They do not qualify GUI Save As,
other operating systems, physical prints or optical color.
