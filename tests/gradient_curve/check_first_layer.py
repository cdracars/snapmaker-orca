"""Slice a real smooth-curve 3MF with a thick first layer and a bounds control.

Usage: python check_first_layer.py <native-smooth-cube.3mf> <slicer.exe> <fresh-output>
The source project must contain the two-anchor 80% to 20% smooth curve prepared
by YAB's native-gradient acceptance corpus. The source archive is never changed.
"""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('slicer', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    source, slicer, output = args.source.resolve(), args.slicer.resolve(), args.output.resolve()
    assert not output.exists(), 'use a fresh output directory'
    source_hash = sha256(source.read_bytes()).hexdigest()
    settings = 'Metadata/project_settings.config'
    with zipfile.ZipFile(source) as archive:
        config = json.loads(archive.read(settings))
        assert 'rc0:0.8:0:0|1:0.2:0:0' in config['mixed_filament_definitions'], 'use the smooth cube case'
        contents = [(info, archive.read(info)) for info in archive.infolist()]
    output.mkdir(parents=True)
    result = {
        'source_sha256': source_hash,
        'executable_sha256': sha256(slicer.read_bytes()).hexdigest(),
        'engine_sha256': sha256(slicer.with_name('Snapmaker_Orca.dll').read_bytes()).hexdigest(),
        'runs': [],
    }
    for name, upper in [('thick-first-layer', '0.2'), ('invalid-later-sublayer', '0.15')]:
        folder = output / name
        folder.mkdir()
        case = folder / (name + '.3mf')
        updated = {**config, 'initial_layer_print_height': '0.3', 'layer_height': '0.2',
                   'mixed_filament_height_lower_bound': '0.01', 'mixed_filament_height_upper_bound': upper}
        with zipfile.ZipFile(case, 'w') as archive:
            for info, content in contents:
                archive.writestr(info, json.dumps(updated).encode() if info.filename == settings else content)
        with zipfile.ZipFile(case) as archive:
            assert all(archive.read(info.filename) == content for info, content in contents if info.filename != settings)
        log = folder / 'cli.log'
        with log.open('wb') as stream:
            try:
                code = subprocess.run([str(slicer), '--slice', '1', '--outputdir', str(folder), str(case)],
                                      cwd=folder, stdout=stream, stderr=subprocess.STDOUT, timeout=180).returncode
            except subprocess.TimeoutExpired:
                code = 'timeout'
        gcode = folder / 'plate_1.gcode'
        row = {'case': name, 'input_sha256': sha256(case.read_bytes()).hexdigest(), 'exit_code': code,
               'gcode_exists': gcode.exists(), 'gcode_sha256': sha256(gcode.read_bytes()).hexdigest() if gcode.exists() else None}
        if name == 'thick-first-layer':
            row['accepted'] = code == 0 and gcode.exists()
            if row['accepted']:
                text = gcode.read_text(encoding='utf8')
                heights = [float(value) for value in re.findall(r'^;HEIGHT:([\d.]+)', text, re.MULTILINE)]
                levels = [float(value) for value in re.findall(r'^;Z:([\d.]+)', text, re.MULTILINE)]
                row['unsplit_first_layer'] = bool(heights and levels) and abs(heights[0] - .3) < 1e-6 and min(levels) >= .3 - 1e-6
                row['later_sublayers_within_bounds'] = len(heights) > 1 and all(.01 - 1e-6 <= h <= .2 + 1e-6 for h in heights[1:])
                row['later_subdivision_present'] = any(h < .2 - 1e-6 for h in heights[1:])
                row['accepted'] &= all(row[key] for key in ['unsplit_first_layer', 'later_sublayers_within_bounds', 'later_subdivision_present'])
        else:
            row['accepted'] = code not in [0, 'timeout'] and not gcode.exists() and \
                'Native gradient curve exceeds the configured sublayer height bounds' in log.read_text(encoding='utf8', errors='replace')
        result['runs'].append(row)
        (output / 'results.json').write_text(json.dumps(result, indent=2) + '\n')
        print(name, code, 'PASS' if row['accepted'] else 'FAIL', flush=True)
    assert sha256(source.read_bytes()).hexdigest() == source_hash, 'source project changed'
    assert all(row['accepted'] for row in result['runs']), 'first-layer regression or later-layer bounds control failed'


if __name__ == '__main__':
    main()
