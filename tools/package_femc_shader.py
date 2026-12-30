"""Build a local FemC shader update. Never collect files from the game or mod profile."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile


def package(dll, version, output):
    if not re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,3}', version):
        raise ValueError("Expected a dotted numeric mod version")
    shader = dll.read_bytes()
    if not shader.startswith(b'MZ') or b'// BakuganFemC shader ABI 1' not in shader:
        raise ValueError("Not a BakuganFemC ABI 1 resource DLL")
    manifest = {
        'id': 'female_mc', 'name': 'Female Protagonist', 'version': version,
        'kind': 'data', 'region': 'BLES00758', 'min_port_version': '1.5.3.4',
        'author': 'Varelis', 'package': 'shader_update',
    }
    files = {'mod.json': (json.dumps(manifest, indent=4) + '\n').encode(),
             'BakuganFemC.dll': shader}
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
    parser.add_argument('--dll', type=Path, default=Path('bakugan-recomp/build/BakuganFemC.dll'))
    args = parser.parse_args()
    package(args.dll, args.version, args.output)
