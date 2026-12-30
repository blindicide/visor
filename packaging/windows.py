"""Stage Qt's platform plug-in and the imported UCRT64 DLL closure."""
from pathlib import Path
import shutil
import subprocess
import sys

prefix = Path(sys.prefix)
dest = Path('stage/bin')
plugin = next(prefix.glob('**/platforms/qwindows.dll'))
(dest / 'platforms').mkdir(exist_ok=True)
shutil.copy2(plugin, dest / 'platforms')
todo = list(dest.rglob('*.dll')) + list(dest.glob('*.exe'))
sources = set(todo)
while todo:
    path = todo.pop()
    for line in subprocess.check_output(['objdump', '-p', path], text=True, errors='replace').splitlines():
        if 'DLL Name:' not in line:
            continue
        dll = prefix / 'bin' / line.split('DLL Name:')[1].strip()
        if dll.is_file() and dll not in sources:
            sources.add(dll)
            todo.append(dll)
            shutil.copy2(dll, dest)

# Include the package inventory and upstream notices alongside the runtime.
licenses = dest / 'licenses'
shutil.copytree(prefix / 'share/licenses', licenses, dirs_exist_ok=True)
(licenses / 'packages.txt').write_bytes(subprocess.check_output(['pacman', '-Q']))
shutil.copy2('README.md',dest)
