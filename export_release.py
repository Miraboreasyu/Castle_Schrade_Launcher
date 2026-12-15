"""Create the self-contained release archive from a local successful build.

Follows workspace packaging rules: the installable zip contains ONLY game-loaded
files under nativePC/plugins/; documentation and reference files remain in the
project directory.
"""
from pathlib import Path
import csv
import hashlib
import io
import json
import re
import zipfile

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'dist'
VERSION = 'v1.4.0'


def main():
    ini = (ROOT / 'auto_quest_start.ini').read_bytes()
    keys = re.findall(r'^([a-z0-9_]+)\s*=', ini.decode('utf-8-sig'), re.M)
    expected_keys = [
        'enabled', 'title_screen_only', 'title_only_hub', 'rehook_on_return',
        'save_slot', 'quest_id', 'dx11_fast', 'dx12_fast',
        'arena_equip_select', 'arena_equip_file', 'arena_dump_sets',
    ]
    if keys != expected_keys:
        raise ValueError(f'Unexpected public settings: {keys}')
    quests = (ROOT / 'quest_ids.csv').read_bytes()
    rows = list(csv.reader(io.StringIO(quests.decode('utf-8-sig'))))
    if len(rows) != 513 or len({row[0] for row in rows[1:]}) != 512:
        raise ValueError('Expected 512 unique quests')
    files = {
        'nativePC/plugins/auto_quest_start.dll': (ROOT / 'auto_quest_start.dll').read_bytes(),
        'nativePC/plugins/auto_quest_start.ini': ini,
    }
    OUT.mkdir(exist_ok=True)
    archive = OUT / f'Castle_Schrade_Launcher-{VERSION}.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, data in files.items():
            z.writestr(name, data)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None and z.namelist() == list(files)
        for name, data in files.items():
            assert z.read(name) == data
    manifest = {
        'archive': archive.name,
        'sha256': hashlib.sha256(archive.read_bytes()).hexdigest(),
        'files': {n: hashlib.sha256(b).hexdigest() for n, b in files.items()},
        'runtime_regression_test': (
            'v1.3.2 DX11/DX12 hub/quest startup, SPL F9, DLSS/FG compat + '
            'Arena/Challenge Hub->uGUIArenaCounter flow, custom 1..64 presets with pagination, '
            'player gear/loadout/item-loadout/layered/weapon-layered/item-bar/radial injection'
        ),
    }
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
