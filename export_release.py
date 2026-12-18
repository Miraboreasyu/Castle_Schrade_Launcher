"""Create the self-contained release archive from a clean build and offline verification.

Follows workspace packaging rules: the installable zip contains ONLY game-loaded
files under nativePC/plugins/; documentation and reference files remain in the
project directory.
"""
from datetime import datetime, timezone
from pathlib import Path
import argparse
import csv
import hashlib
import io
import json
import re
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parent
OUT = ROOT / 'dist'
DEFAULT_VERSION = 'v1.4.0'

EXPECTED_PUBLIC_KEYS = [
    'enabled', 'title_screen_only', 'title_only_hub', 'rehook_on_return',
    'save_slot', 'quest_id', 'dx11_fast', 'dx12_fast',
    'arena_equip_select',
]


def git_info():
    commit = None
    dirty = None
    try:
        r = subprocess.run(
            ['git', '-C', str(ROOT), 'rev-parse', 'HEAD'],
            capture_output=True, text=True, check=True,
        )
        commit = r.stdout.strip()
        s = subprocess.run(
            ['git', '-C', str(ROOT), 'status', '--porcelain'],
            capture_output=True, text=True, check=True,
        )
        dirty = bool(s.stdout.strip())
    except Exception:
        pass
    return commit, dirty


def run_clean_build():
    for artifact in ('auto_quest_start.dll', 'auto_quest_start.obj', 'arena_equip.obj', 'hook.obj',
                     'overlay_panel.obj', 'memory.obj', 'ctx_hook.obj',
                     'auto_quest_start.exp', 'auto_quest_start.lib'):
        p = ROOT / artifact
        if p.exists():
            p.unlink()
    subprocess.run(['cmd', '/c', str(ROOT / 'build.bat')], cwd=str(ROOT), check=True)


def run_offline_tests():
    results = {}
    for script_rel in ('tests/verify_source.py', 'tests/verify_modes.py'):
        script = ROOT / script_rel
        proc = subprocess.run(
            [sys.executable, str(script)],
            cwd=str(ROOT),
            capture_output=True,
            text=True,
        )
        lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
        results[script_rel] = {
            'passed': proc.returncode == 0,
            'returncode': proc.returncode,
            'summary': lines[-3:] if lines else [],
        }
        if proc.returncode != 0:
            if proc.stdout:
                sys.stderr.write(proc.stdout)
            if proc.stderr:
                sys.stderr.write(proc.stderr)
            raise RuntimeError(f'Offline test failed: {script_rel} (exit {proc.returncode})')
    return results


def main():
    parser = argparse.ArgumentParser(description='Build, verify, and package Castle Schrade Launcher.')
    parser.add_argument('--version', default=DEFAULT_VERSION, help=f'Archive version label (default: {DEFAULT_VERSION})')
    parser.add_argument('--skip-build', action='store_true', help='Package existing DLL without running a clean build')
    parser.add_argument('--skip-tests', action='store_true', help='Skip offline verification scripts')
    parser.add_argument(
        '--live-regression',
        default=None,
        help='In-game runtime regression record verified against THIS built DLL SHA-256',
    )
    args = parser.parse_args()

    ini = (ROOT / 'auto_quest_start.ini').read_bytes()
    keys = re.findall(r'^([a-z0-9_]+)\s*=', ini.decode('utf-8-sig'), re.M)
    if keys != EXPECTED_PUBLIC_KEYS:
        raise ValueError(f'Unexpected public settings: {keys}')

    quests = (ROOT / 'quest_ids.csv').read_bytes()
    rows = list(csv.reader(io.StringIO(quests.decode('utf-8-sig'))))
    if len(rows) != 513 or len({row[0] for row in rows[1:]}) != 512:
        raise ValueError('Expected 512 unique quests')

    clean_build = not args.skip_build
    if clean_build:
        run_clean_build()

    dll_path = ROOT / 'auto_quest_start.dll'
    if not dll_path.is_file():
        raise FileNotFoundError(f'Built DLL not found: {dll_path}')

    offline_tests = {'status': 'skipped', 'suites': {}} if args.skip_tests else {
        'status': 'passed',
        'suites': run_offline_tests(),
    }

    dll_bytes = dll_path.read_bytes()
    dll_sha256 = hashlib.sha256(dll_bytes).hexdigest()
    files = {
        'nativePC/plugins/auto_quest_start.dll': dll_bytes,
        'nativePC/plugins/auto_quest_start.ini': ini,
    }

    OUT.mkdir(exist_ok=True)
    archive = OUT / f'Castle_Schrade_Launcher-{args.version}.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, data in files.items():
            z.writestr(name, data)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None and z.namelist() == list(files)
        for name, data in files.items():
            assert z.read(name) == data

    commit, dirty = git_info()
    if args.live_regression:
        live_regression = {
            'status': 'recorded',
            'verified_dll_sha256': dll_sha256,
            'notes': args.live_regression,
        }
    else:
        live_regression = {
            'status': 'pending',
            'verified_dll_sha256': None,
            'notes': None,
        }

    manifest = {
        'version': args.version,
        'archive': archive.name,
        'sha256': hashlib.sha256(archive.read_bytes()).hexdigest(),
        'git_commit': commit,
        'git_dirty': dirty,
        'build': {
            'clean_build': clean_build,
            'built_at_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
            'dll_sha256': dll_sha256,
        },
        'files': {n: hashlib.sha256(b).hexdigest() for n, b in files.items()},
        'offline_tests': offline_tests,
        'live_regression': live_regression,
    }
    (OUT / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
