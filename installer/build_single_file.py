"""Run from an x64 MSVC developer prompt. Produces one self-extracting EXE.

Uses the Windows CAB extractor at runtime, not an installer or PowerShell.
The bootstrap links the C++ runtime statically; Qt's runtime is bundled app-local.
"""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--package', required=True, type=Path)
parser.add_argument('--output', required=True, type=Path)
parser.add_argument('--build-dir', required=True, type=Path)
parser.add_argument('--crt-dir', required=True, type=Path)
parser.add_argument('--reuse-cab', action='store_true', help='Reuse an existing cabinet only when its complete file manifest matches')
parser.add_argument('--compression', choices=['mszip', 'lzx'], default='mszip', help='MSZIP builds quickly; LZX produces a smaller file')
args = parser.parse_args()
package, output, build, crt = (p.resolve() for p in (args.package, args.output, args.build_dir, args.crt_dir))
source = Path(__file__).resolve().parent
build.mkdir(parents=True, exist_ok=True)
payload = build / 'payload'
payload.mkdir(exist_ok=True)
# Source folder is a deployed application, never a user's profile.
files = []
for p in sorted(package.rglob('*')):
    if not p.is_file():
        continue
    relative = p.relative_to(package)
    if any(part in {'data', 'backups', '.git'} for part in relative.parts) or p.name in {'preferences.ini', 'settings.ini', 'vc_redist.x64.exe'} or p.suffix in {'.sqlite', '.db', '.pdb'}:
        continue
    files.append((p, relative))
for p in sorted(crt.glob('*.dll')):
    files.append((p, Path(p.name)))
assert any(p.name == 'msvcp140.dll' for p, _ in files), 'MSVC x64 app-local runtime missing'
assert any(str(r) == 'FocusDesk.exe' for _, r in files), 'Deployed application missing'
manifest = []
for p, relative in files:
    target = payload / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(p, target)
    manifest.append(hashlib.sha256(target.read_bytes()).hexdigest() + '\t' + relative.as_posix())
manifest_text = '\n'.join(manifest) + '\n'
reuse = args.reuse_cab and (build / 'payload.cab').is_file() and (build / 'files.sha256').is_file() and (build / 'files.sha256').read_text(encoding='utf-8') == manifest_text
(build / 'files.sha256').write_text(manifest_text, encoding='utf-8', newline='\n')
build_id = '0.9.2-' + hashlib.sha256(manifest_text.encode()).hexdigest()[:16]
(build / 'single_file_build.h').write_text('#define FOCUSDESK_SINGLE_FILE_ID L"' + build_id + '"\n', encoding='ascii')
ddf = ['.OPTION EXPLICIT', '.Set Cabinet=on', '.Set Compress=on', '.Set CompressionType=' + args.compression.upper(), '.Set CabinetNameTemplate=payload.cab', '.Set DiskDirectoryTemplate=.', '.Set MaxDiskSize=0', '.Set MaxCabinetSize=0', '.Set FolderSizeThreshold=0', '.Set CabinetFileCountThreshold=0', '.Set FolderFileCountThreshold=0']
if args.compression == 'lzx':
    ddf.append('.Set CompressionMemory=21')
for _, relative in files:
    ddf.append('"' + str(payload / relative) + '" "' + str(relative) + '"')
(build / 'payload.ddf').write_text('\n'.join(ddf) + '\n', encoding='ascii')
if not reuse:
    with (build / 'makecab.log').open('w', encoding='utf-8') as log:
        subprocess.run(['makecab.exe', '/V0', '/F', str(build / 'payload.ddf')], cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
assert (build / 'payload.cab').is_file()
def rcpath(p):
    return str(p).replace('\\', '/')
rc = '\n'.join([
    '1 ICON "' + rcpath(source.parent / 'assets/focusdesk.ico') + '"',
    '101 RCDATA "' + rcpath(build / 'payload.cab') + '"',
    '102 RCDATA "' + rcpath(build / 'files.sha256') + '"',
    '1 24 "' + rcpath(source / 'single_file.manifest') + '"',
    '1 VERSIONINFO FILEVERSION 0,9,2,0 PRODUCTVERSION 0,9,2,0 FILEOS 0x40004 FILETYPE 1',
    'BEGIN BLOCK "StringFileInfo" BEGIN BLOCK "040904b0" BEGIN',
    'VALUE "FileDescription", "FocusDesk Single File\\0"',
    'VALUE "FileVersion", "0.9.2\\0"',
    'VALUE "ProductName", "FocusDesk\\0"',
    'VALUE "ProductVersion", "0.9.2\\0"',
    'END END BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x409, 1200 END END',
])
(build / 'single_file.rc').write_text(rc + '\n', encoding='ascii')
subprocess.run(['rc.exe', '/nologo', '/fo', str(build / 'single_file.res'), str(build / 'single_file.rc')], cwd=build, check=True)
output.parent.mkdir(parents=True, exist_ok=True)
subprocess.run(['cl.exe', '/nologo', '/std:c++20', '/O2', '/MT', '/EHsc', '/W4', '/utf-8', '/DUNICODE', '/D_UNICODE', '/I' + str(build), str(source / 'single_file.cpp'), str(build / 'single_file.res'), '/Fe:' + str(output), '/link', '/SUBSYSTEM:WINDOWS', '/MANIFEST:NO', 'setupapi.lib', 'shell32.lib', 'ole32.lib', 'uuid.lib', 'bcrypt.lib', 'user32.lib'], cwd=build, check=True)
summary = {'file': output.name, 'sha256': hashlib.sha256(output.read_bytes()).hexdigest(), 'size': output.stat().st_size, 'runtime_id': build_id, 'files': len(files)}
(build / 'build-result.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
print(json.dumps(summary, indent=2), flush=True)
