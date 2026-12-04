"""Exercise the native single-file bootstrap using only an isolated workspace.

python tests/single_file_smoke.py --exe C:/path/FocusDesk.exe --work C:/isolated/check
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import time

parser = argparse.ArgumentParser()
parser.add_argument('--exe', required=True, type=Path)
parser.add_argument('--work', required=True, type=Path)
args = parser.parse_args()
work = args.work.resolve()
work.mkdir(parents=True, exist_ok=True)
portable = work / 'single executable - José'
portable.mkdir(exist_ok=True)
exe = portable / 'FocusDesk.exe'
shutil.copyfile(args.exe.resolve(), exe)
assert list(portable.iterdir()) == [exe], 'Test launch directory must contain only the EXE'
cache = work / 'runtime cache - José'
env = os.environ.copy()
windows = env.get('SystemRoot', env.get('SYSTEMROOT', 'C:\\Windows'))
env['PATH'] = windows + '\\System32;' + windows
env['QT_PLUGIN_PATH'] = ''
env.pop('QTDIR', None)
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
def launch(*arguments):
    start = time.monotonic()
    result = subprocess.run([str(exe), '--single-file-cache', str(cache), *arguments], cwd=portable, env=env, startupinfo=startup, capture_output=True, timeout=90)
    assert result.returncode == 0, (result.returncode, result.stderr.decode(errors='replace'))
    return round(time.monotonic() - start, 3)
results = {}
results['first_extraction_seconds'] = launch('--single-file-verify')
runtime = next(p.parent for p in cache.glob('*/FocusDesk.exe') if '.previous-' not in p.parent.name)
stamp = (runtime / 'FocusDesk.exe').stat().st_mtime_ns
results['cached_verification_seconds'] = launch('--single-file-verify')
assert (runtime / 'FocusDesk.exe').stat().st_mtime_ns == stamp, 'Healthy cache was re-extracted'
for name in ['Qt6Charts.dll', 'Qt6Sql.dll', 'Qt6Multimedia.dll', 'Qt6Network.dll', 'msvcp140.dll', 'vcruntime140.dll', 'plugins/platforms/qwindows.dll', 'plugins/sqldrivers/qsqlite.dll']:
    assert (runtime / name).is_file(), name
missing = runtime / 'Qt6Network.dll'
assert missing.resolve().is_relative_to(work)
expected = hashlib.sha256(missing.read_bytes()).hexdigest()
missing.unlink()
launch('--single-file-verify')
assert hashlib.sha256(missing.read_bytes()).hexdigest() == expected
corrupted = runtime / 'Qt6Sql.dll'
assert corrupted.resolve().is_relative_to(work)
expected = hashlib.sha256(corrupted.read_bytes()).hexdigest()
with corrupted.open('r+b') as file:
    file.write(b'BROKEN')
launch('--single-file-verify')
assert hashlib.sha256(corrupted.read_bytes()).hexdigest() == expected
preview = work / 'single-file-app.png'
results['application_preview_seconds'] = launch('--single-file-wait', '--data-dir', str(work / 'isolated profile'), '--preview', str(preview), '--preview-page', '4', '--preview-settings-tab', '1', '--preview-focus-tab', '2')
assert preview.is_file() and preview.stat().st_size > 1000
concurrent_cache = work / 'concurrent extraction'
processes = [subprocess.Popen([str(exe), '--single-file-cache', str(concurrent_cache), '--single-file-verify'], cwd=portable, env=env, startupinfo=startup, stdout=subprocess.PIPE, stderr=subprocess.PIPE) for _ in range(2)]
for process in processes:
    stdout, stderr = process.communicate(timeout=90)
    assert process.returncode == 0, (process.returncode, stderr.decode(errors='replace'))
assert len(list(concurrent_cache.glob('*/FocusDesk.exe'))) == 1
assert not list(concurrent_cache.glob('*.staging-*'))
assert list(portable.iterdir()) == [exe], 'Launcher wrote dependencies beside the portable EXE'
results.update(first_extraction='passed', cached_launch='passed', unicode_and_spaces='passed', missing_dll_repair='passed', corrupted_dll_repair='passed', qt_and_microsoft_runtimes_bundled='passed', actual_app_launch_with_clean_path='passed', simultaneous_launches='passed')
(work / 'results.json').write_text(json.dumps(results, indent=2) + '\n', encoding='utf-8')
print(json.dumps(results, indent=2), flush=True)
