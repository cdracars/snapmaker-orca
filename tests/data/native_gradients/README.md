# Native gradient fixture

`parts.3mf` retains the 36 triangles, three unequal-height parts and transforms
from PrusaSlicer's [wipe-tower fixture at a765244](https://github.com/prusa3d/PrusaSlicer/blob/a765244dc9b12d8c2c9927596cf2a393bf67ff04/src/slic3r-shared/test/data/wipe_tower.3mf).
The geometry belongs to that upstream fixture and its contributors.

YAB converted the project to the native Snapmaker representation and added a
controlled two-ingredient custom curve with per-part restart. The source case
has SHA-256 `6e1006e8740c0d88000badd00775278abdfcc2cc7dbd4b944e7d287f41ad2cae`.
This copy narrows project settings to the fields needed by the native tests.
Every other archive member matches that source case. It is a test input, not a
printer-ready profile.

The material integration tests load this actual 3MF, assign shared native
materials and save/reload twice before slicing. Shared identities, unused
records, typed settings, escaped attributes and local overrides survive.
`materials/prepare.py` creates reader fixtures for malformed records and
occupied material IDs. See the developer reference for the versioned table.
