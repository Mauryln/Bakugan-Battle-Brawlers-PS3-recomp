"""Build a native FemC update. Never collect files from the game or mod profile."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import zipfile


def build_runtime():
    build = Path(__file__).resolve().parents[1] / 'bakugan-recomp' / 'build'
    env = os.environ.copy()
    command = ['cmake', '--build', '.', '--target', 'BakuganFemC']
    if os.name == 'nt' and not env.get('VCToolsInstallDir'):
        # Use the VS installation selected by the existing clang-cl build.
        cache = (build / 'CMakeCache.txt').read_text(encoding='utf-8')
        compiler = re.search(r'^CMAKE_CXX_COMPILER:[^=]+=(.+)$', cache, re.M)
        if compiler:
            for parent in Path(compiler[1]).parents:
                dev = parent / 'Common7' / 'Tools' / 'VsDevCmd.bat'
                if dev.is_file():
                    env['FEMC_VS_DEV'] = str(dev)
                    command = ('cmd.exe /d /c call "%FEMC_VS_DEV%" -arch=x64 >nul && '
                               'cmake --build . --target BakuganFemC')
                    break
    subprocess.run(command, cwd=build, env=env, check=True)
    return build / 'BakuganFemC.dll'


def package(dll, version, output, assets, *, dual_region=False):
    if not re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,3}', version):
        raise ValueError("Expected a dotted numeric mod version")
    runtime = dll.read_bytes()
    if (not runtime.startswith(b'MZ') or b'BakuganFemC/1' not in runtime or
            b'BakuganFemC_GetApi\0' not in runtime):
        raise ValueError("Not a BakuganFemC ABI 1 native DLL")
    manifest = {
        'id': 'female_mc', 'name': 'Female Protagonist', 'version': version,
        'kind': 'femc_native', 'region': 'BLES00758', 'min_port_version': '1.5.3.4',
        'author': 'Varelis', 'package': 'runtime_update',
    }
    if dual_region:
        if tuple(map(int, version.split('.'))) < (1, 3):
            raise ValueError("Dual-region support requires FemC 1.3 or later")
        manifest['region_us'] = 'BLUS30356'
    files = {'mod.json': (json.dumps(manifest, indent=4) + '\n').encode(),
             'BakuganFemC.dll': runtime}
    # Only explicitly authored assets from a dedicated staging directory.
    if assets:
        if not assets.is_dir():
            raise ValueError("Missing authored asset directory")
        for path in sorted(assets.rglob('*')):
            if path.is_dir():
                continue
            name = path.relative_to(assets).as_posix()
            if (path.is_symlink() or not path.resolve().is_relative_to(assets.resolve()) or
                    path.suffix not in {'.glb', '.png', '.json', '.anim'} or
                    name.lower() == 'mod.json' or name.lower().startswith('voices/')):
                raise ValueError(f'Unsupported staged asset: {name}')
            files[name] = path.read_bytes()
    files['checksums.sha256'] = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, data in files.items()
    ).encode()
    with zipfile.ZipFile(output, 'x', compression=zipfile.ZIP_DEFLATED) as archive:
        for name, data in files.items():
            archive.writestr('female_mc/' + name, data)
    with zipfile.ZipFile(output) as archive:
        assert archive.testzip() is None
        assert all(archive.read('female_mc/' + name) == data for name, data in files.items())
    print(hashlib.sha256(output.read_bytes()).hexdigest(), output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('version')
    parser.add_argument('output', type=Path)
    parser.add_argument('--dll', type=Path, help='Use a prebuilt DLL instead of compiling the mod')
    parser.add_argument('--assets', type=Path, help='Dedicated directory of original assets only')
    parser.add_argument('--dual-region', action='store_true', help='Opt into BLUS30356 on a compatible port')
    args = parser.parse_args()
    package(args.dll or build_runtime(), args.version, args.output, args.assets, dual_region=args.dual_region)
