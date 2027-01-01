"""Prepare the optional guest ABI for the pinned PC image."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile

repo = Path(__file__).resolve().parents[1]
build = repo / 'build/linux'
loader = Path('system/lib/ld-musl-aarch64.so.1')
stubs = Path(str(loader) + '.stubs')
zlib = Path('system/lib64/chipset-sdk-sp/libshared_libz.z.so')
fallback = zlib.with_name('libdm_fallback.z.so')
root = build / 'stock/root'
folder = build / 'fast'
pinned = {
    loader: 'deba466b7676af3c06d8f88ac4c19a8123ec7917e97b544a7bc911b465b25d4c',
    stubs: '5b3e1cedad76b68c34fe6b73d18974fcd2b56791272ad28d0cc57ed01ee68e87',
    zlib: '448a2261399f88dad5b9a9c056c4a0e3bc37ccd97dc013850bb752113fab9226',
}
sites = {
    'move': (0x148d90, 0xcb01000e),
    'fill': (0x148f40, 0x12001c21),
    'compare': (0x148ba8, 0x92400c26),
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def inputs(layer):
    blobs = {}
    for name, expected in pinned.items():
        data = ((root if name == zlib else layer) / name).read_bytes()
        if digest(data) != expected:
            raise ValueError(f'unsupported fast layer input: {name}')
        blobs[name] = data
    return blobs


def hashes(d):
    return ''.join(digest((d / path).read_bytes()) + '\n' for path in (loader, stubs, zlib, fallback))


def check(layer):
    inputs(layer)
    dest = folder / 'layer'
    if (folder / 'manifest').read_text() != hashes(dest):
        raise ValueError('inconsistent fast layer')
    return dest


def run(*args):
    subprocess.run(args, check=True)


def prepare(sdk):
    blobs = inputs(build / 'loader')
    arch = 'aarch64-linux-musl'
    cc = ['clang', '--target=' + arch, '--sysroot=' + str(sdk),
          '-march=armv8.2-a',
          '-mno-outline-atomics', '-fno-stack-protector', '-O2', '-fPIC',
          '-Wall', '-Wextra', '-Werror', '-c']
    ld = ['ld.lld', '-z', 'max-page-size=16384', '--eh-frame-hdr']
    libc = root / 'system/lib64/libc.so'
    with tempfile.TemporaryDirectory(dir=build, prefix='fast-build-') as temp:
        d = Path(temp)
        overlay = d / 'layer'
        (overlay / loader).parent.mkdir(parents=True)
        (overlay / zlib).parent.mkdir(parents=True)
        run(*cc, repo / 'linux/fast_memory.S', '-o', d/'memory.o')
        # Firmware.library maps the stubs immediately after the last PT_LOAD.
        base = 0x506000 + len(blobs[stubs])
        defs = [f'--defsym={key}_resume={addr+4:#x}' for key, (addr, _) in sites.items()]
        run('ld.lld', '-e', 'dm_move', f'-Ttext={base:#x}', *defs, d/'memory.o', '-o', d/'entry')
        run('llvm-objcopy', '-O', 'binary', '--only-section=.text', d/'entry', d/'extra')
        nm = subprocess.check_output(['llvm-nm', '--defined-only', d/'entry'], text=True)
        entries = {name: int(addr, 16) for addr, kind, name in
                   (line.split() for line in nm.splitlines()) if kind == 'T'}
        data = bytearray(blobs[loader])
        extra = (d/'extra').read_bytes()
        for name, (addr, expected) in sites.items():
            offset = addr - 0x1000  # executable segment VA minus file offset
            target = entries['dm_' + name]
            delta = target - addr
            if (struct.unpack_from('<I', data, offset)[0] != expected or
                    not base <= target < base + len(extra) or delta % 4 or not 0 < delta < 1 << 27):
                raise ValueError('incompatible memory operation layout')
            struct.pack_into('<I', data, offset, 0x14000000 | (delta >> 2))
        (overlay / loader).write_bytes(data)
        (overlay / loader).chmod(0o700)
        (overlay / stubs).write_bytes(blobs[stubs] + extra)
        # Use the public zlib + MiniZip source, without renaming the stock DSO.
        source = build / 'refs/ohos-zlib'
        revision = '7edd42a1366a6d8dbd26a6c65c00f57dac348511'
        if not source.exists():
            run('git', 'init', '-q', source)
        git = ['git', '-C', source]
        if subprocess.run([*git, 'cat-file', '-e', revision + '^{commit}'],
                          stderr=subprocess.DEVNULL).returncode:
            run(*git, 'fetch', '--depth=1',
                'https://github.com/openharmony/third_party_zlib.git', revision)
        src = d/'src'
        src.mkdir()
        subprocess.run(['tar', 'xf', '-', '-C', src], check=True,
                       input=subprocess.check_output([*git, 'archive', revision]))
        names = ('adler32 compress crc32 deflate gzclose gzlib gzread gzwrite '
                 'infback inffast inflate inftrees trees uncompr zutil '
                 'contrib/minizip/ioapi contrib/minizip/unzip contrib/minizip/zip')
        run('clang', '--target=' + arch, '--sysroot=' + str(sdk), '-fuse-ld=lld',
            '-nostdlib', '-shared', '-fPIC', '-O2', '-mno-outline-atomics',
            '-DHAVE_UNISTD_H', '-D_LARGEFILE64_SOURCE', '-Wl,--no-undefined',
            '-Wl,-z,max-page-size=16384', '-Wl,-soname,' + fallback.name, '-I', src,
            *(src/(name + '.c') for name in names.split()), libc, '-o', overlay/fallback)
        run(*cc, repo / 'linux/fast_zlib.c', '-o', d/'z.o')
        run(*ld, '-shared', '-soname', zlib.name, '-z', 'defs', d/'z.o',
            '--no-as-needed', overlay / fallback, libc, '-o', overlay / zlib)
        run(*cc, '-fno-builtin', repo / 'linux/fast_probe.c', '-o', d/'probe.o')
        run(*ld, '-pie', '-dynamic-linker', '/' + str(loader),
            sdk / 'usr/lib' / 'Scrt1.o', d/'probe.o',
            root / zlib, libc, '-o', d/'dm-fast')
        (d/'manifest').write_text(hashes(overlay))
        for f in [Path('layer')/x for x in (loader, stubs, fallback, zlib)] + [Path('dm-fast'), Path('manifest')]:
            (folder/f).parent.mkdir(parents=True, exist_ok=True)
            (d/f).replace(folder/f)
    check(build / 'loader')


if __name__ == '__main__':
    os.umask(0o077)
    prepare(Path(subprocess.check_output([Path(__file__).with_name('sysroot')], text=True).strip()))
