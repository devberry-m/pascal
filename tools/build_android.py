#!/usr/bin/env python3
"""Build the Android app: tools/build_android.py [--abi ABI]... [--out FOLDER] [--sdl FOLDER]

The app holds no game data and no code made from it: it runs the player's own ROM in the interpreter. So no ROM is
needed here either, only a JDK (JAVA_HOME) and the Android SDK (ANDROID_HOME) with a platform, build-tools and an NDK.

Without PASCAL_KEYSTORE the app is signed with a key of this computer, good for trying it out. Android only updates an
app with one that has the same key. For a release set PASCAL_KEYSTORE and PASCAL_KEYSTORE_PASSWORD (key "pascal")."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MIN_SDK, TARGET_SDK = 28, 35
LAUNCHER = ('common/fonts', 'common/img', 'consoles/snes/img')
CORES = 'snesrecomp/external/shared-cores/*'
NOTICES = ('snesrecomp/THIRD_PARTY_ATTRIBUTION.md', 'snesrecomp/LICENSE', 'snesrecomp/PERMISSIONS.md',
           f'{CORES}/LICENSE', f'{CORES}/LICENSE-*', f'{CORES}/LICENSES/*', f'{CORES}/licenses/*',
           'snesrecomp/third_party/psxrecomp_color_lut/*', 'snesrecomp/tools/release/licenses/static/*.txt',
           'recomp-ui/src/third_party/imgui/LICENSE.txt', 'libs/recomp-achievements/LICENSE',
           'libs/recomp-achievements/sdk/third_party/*/LICENSE')


def newest(folder):
    found = sorted(folder.iterdir(), key=lambda p: [int(n) for n in re.findall(r'\d+', p.name)]) if folder.is_dir() else []
    if not found:
        sys.exit(f'build_android.py: nothing in {folder}')
    return found[-1]


def run(*command, **options):
    subprocess.run([str(c) for c in command], check=True, **options)


def version_code(version):
    """The number by which Android tells which app is newer: betas (1 to 49), release candidates (51 to 98), release (99).
    The first beta was called 0.2.0 and had 200001, so everything since 0.1.2 starts above it."""
    major, minor, patch = (int(n) for n in re.match(r'(\d+)\.(\d+)\.(\d+)', version).groups())
    pre = re.search(r'-(alpha|beta|rc)\.?(\d+)', version)
    last = 99 if not pre else 50 + min(int(pre[2]), 48) if pre[1] == 'rc' else min(int(pre[2]), 49)
    return 1_000_000 + (major * 1_000_000 + minor * 1_000 + patch) * 100 + last


def tracked(folder, repo=ROOT):
    """The files of a folder that git knows, or all of them where the folder came without git."""
    if (repo / '.git').exists():
        names = subprocess.check_output(['git', '-C', str(repo), 'ls-files', '-z', '--', folder], text=True)
        files = [repo / name for name in names.split('\0') if name]
    else:
        files = sorted(p for p in (repo / folder).rglob('*') if p.is_file())
    if not files:
        sys.exit(f'build_android.py: no files in {repo / folder}')
    return files


def notices(root=ROOT):
    """The notices of the code linked into the app. They keep their folders, because the texts point to each other."""
    files = {}
    for pattern in NOTICES:
        found = [p for p in root.glob(pattern) if p.is_file()]
        if not found:
            sys.exit(f'build_android.py: no notice in {root / pattern}')
        files |= {f'licenses/{p.relative_to(root).as_posix()}': p for p in found}
    return files


def content(target, sdl):
    """The files the game reads, in the places where a build for the desktop puts them."""
    files = {p.relative_to(ROOT).as_posix(): p for folder in ('fonts', 'translations', 'mods') for p in tracked(folder)}
    ui = ROOT / 'recomp-ui'
    for folder in LAUNCHER:
        files |= {f'assets/{p.parent.name}/{p.name}': p for p in tracked(f'assets/{folder}', ui) if p.suffix != '.md'}
    brand = ROOT / 'launcher_assets/img/brand_game.tga'
    if brand.is_file():
        files['assets/img/brand_game.tga'] = brand
    files |= {'licenses/Pascal.txt': ROOT / 'LICENSE', 'licenses/recomp-ui.txt': ui / 'LICENSE',
              'licenses/SDL3.txt': sdl / 'LICENSE.txt'}
    files |= {f'licenses/recomp-ui-{p.parent.name}.md': p for p in tracked('assets/common', ui) if p.name == 'NOTICE.md'}
    files |= notices()
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as out:
        for name, path in sorted(files.items()):
            out.write(path, name)


def own_manifest(data):
    """Add 0x80000000 to configChanges: new colors or fonts of the system. aapt2 has no name for it, and an activity
    that does not take it is started again, which would end the game."""
    data, count = re.subn(rb'(\x08\x00\x00\x11..\x00)\x50', rb'\g<1>' + b'\xd0', data, flags=re.S)
    if count != 1:
        sys.exit('configChanges was not found in the manifest')
    return data


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument('--abi', action='append', help='arm64-v8a (the default), x86_64')
    options.add_argument('--out', type=Path, default=ROOT / 'build-android')
    options.add_argument('--sdl', type=Path, help='the source of SDL3, to save the download')
    options.add_argument('--jobs', default=str(os.cpu_count()))
    a = options.parse_args()
    out, sdk = a.out.resolve(), Path(os.environ['ANDROID_HOME'])
    java = Path(os.environ['JAVA_HOME']) / 'bin'
    tools, android = newest(sdk / 'build-tools'), sdk / f'platforms/android-{TARGET_SDK}/android.jar'
    ndk, stage = newest(sdk / 'ndk'), out / 'app'
    version = (ROOT / 'VERSION').read_text().strip()
    code = version_code(version)

    shutil.rmtree(stage, ignore_errors=True)
    for folder in ('assets', 'classes', 'dex'):
        (stage / folder).mkdir(parents=True)
    run(sys.executable, ROOT / 'tools/interp_tables.py', out / 'gen')
    for abi in a.abi or ['arm64-v8a']:
        build = out / abi
        run('cmake', '-S', ROOT, '-B', build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            '-DSNESRECOMP_BUILD_PROFILE=release', '-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON',
            f'-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-Bsymbolic -Wl,--version-script={ROOT}/android/exports.map',
            f'-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake', f'-DANDROID_ABI={abi}',
            f'-DANDROID_PLATFORM=android-{MIN_SDK}', f'-DPASCAL_GEN_DIR={out}/gen',
            *([f'-DFETCHCONTENT_SOURCE_DIR_SDL3={a.sdl.resolve()}'] if a.sdl else []), stdout=subprocess.DEVNULL)
        run('cmake', '--build', build, '-j', a.jobs)
        (stage / 'lib' / abi).mkdir(parents=True)
        strip = next(ndk.glob('toolchains/llvm/prebuilt/*/bin/llvm-strip*'))
        run(strip, '--strip-unneeded', '-o', stage / 'lib' / abi / 'libmain.so', build / 'libmain.so')
        sdl = Path(re.search(r'SDL3_SOURCE_DIR:\w+=(.+)', (build / 'CMakeCache.txt').read_text())[1])

    content(stage / 'assets/content.zip', sdl)
    run(tools / 'aapt2', 'compile', '--dir', ROOT / 'android/res', '-o', stage / 'res.zip')
    run(tools / 'aapt2', 'link', '-o', stage / 'linked.apk', '-I', android, '--manifest',
        ROOT / 'android/AndroidManifest.xml', '--min-sdk-version', MIN_SDK, '--target-sdk-version', TARGET_SDK,
        '--version-code', code, '--version-name', version, '-A', stage / 'assets', stage / 'res.zip')
    sources = [*(sdl / 'android-project/app/src/main/java').rglob('*.java'), *(ROOT / 'android/java').rglob('*.java')]
    run(java / 'javac', '-nowarn', '-Xlint:-options', '-source', '11', '-target', '11', '-encoding', 'UTF-8',
        '-classpath', android, '-d', stage / 'classes', *sources)
    env = dict(os.environ, PATH=f'{java}{os.pathsep}{os.environ["PATH"]}')
    run(tools / 'd8', '--release', '--min-api', MIN_SDK, '--lib', android, '--output', stage / 'dex',
        *(stage / 'classes').rglob('*.class'), env=env)
    with zipfile.ZipFile(stage / 'linked.apk') as linked, zipfile.ZipFile(stage / 'bare.apk', 'w') as apk:
        for entry in linked.infolist():
            data = linked.read(entry)
            apk.writestr(entry, own_manifest(data) if entry.filename == 'AndroidManifest.xml' else data)
        apk.write(stage / 'dex/classes.dex', 'classes.dex', zipfile.ZIP_DEFLATED)
        for library in sorted((stage / 'lib').rglob('*.so')):
            apk.write(library, library.relative_to(stage).as_posix(), zipfile.ZIP_STORED)
    run(tools / 'zipalign', '-f', '-P', '16', '4', stage / 'bare.apk', stage / 'aligned.apk')

    store = os.environ.get('PASCAL_KEYSTORE')
    password = os.environ.get('PASCAL_KEYSTORE_PASSWORD', 'android') if store else 'android'
    name = f'pascal-{version}-android.apk' if store else f'pascal-{version}-android-test.apk'
    if not store:
        store = out / 'test.keystore'
        if not store.exists():
            run(java / 'keytool', '-genkeypair', '-keystore', store, '-storepass:env', 'KEY', '-alias', 'pascal',
                '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=Pascal test',
                env=dict(env, KEY=password))
    run(tools / 'apksigner', 'sign', '--ks', store, '--ks-key-alias', 'pascal', '--ks-pass', 'env:KEY', '--out',
        out / name, stage / 'aligned.apk', env=dict(env, KEY=password))
    run(sys.executable, ROOT / 'scripts/scan_release.py', out / name)
    print(out / name, f'{(out / name).stat().st_size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
