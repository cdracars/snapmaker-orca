# Material reader fixtures

`prepare.py` preserves every mesh and transform from `../parts.3mf` and changes
only `Metadata/model_settings.config`. Regenerate with
`python tests/data/native_gradients/materials/prepare.py`.

The valid project binds three parts to one material and keeps an unused record.
The remaining projects contain an undefined reference, unsupported table
version, duplicate ID, unknown option, invalid integer, invalid enum or duplicate
key. The native test loads them with general substitutions enabled, so material
validation must remain strict. It also imports into an occupied material ID and
checks that the existing material survives.
