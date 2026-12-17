"""Regenerate native material reader fixtures without changing geometry."""
from pathlib import Path
import zipfile
root = Path(__file__).resolve().parent
with zipfile.ZipFile(root.parent / 'parts.3mf') as archive:
    entries = {name: archive.read(name) for name in archive.namelist()}
base = entries['Metadata/model_settings.config'].decode()
table = '<materials version="1"><material id="shared"><metadata type="attribute" key="name" value="Imported"/><metadata type="config" key="extruder" value="5"/></material><material id="unused"/></materials>'
valid = base.replace('<config>', '<config>' + table).replace('<part ', '<part material_id="shared" ')
cases = {'valid':valid, 'undefined':valid.replace('material_id="shared"','material_id="missing"'),
         'version':valid.replace('version="1"','version="2"'),
         'duplicate':valid.replace('<material id="unused"/>','<material id="shared"/>'),
         'unknown-option':valid.replace('key="extruder"','key="no_such_material_option"',1),
         'invalid-value':valid.replace('value="5"','value="invalid"',1),
         'invalid-enum':valid.replace('key="extruder" value="5"','key="fuzzy_skin" value="invalid"',1),
         'duplicate-key':valid.replace('</material>', '<metadata type="config" key="extruder" value="3"/></material>',1)}
for name, xml in cases.items():
    with zipfile.ZipFile(root / (name + '.3mf'), 'w', zipfile.ZIP_DEFLATED) as archive:
        for member, data in entries.items():
            archive.writestr(member, xml.encode() if member == 'Metadata/model_settings.config' else data)
