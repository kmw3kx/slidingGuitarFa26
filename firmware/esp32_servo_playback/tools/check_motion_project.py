"""Execute the real controller/protocol tests, check UI scripts and optional IDF syntax."""
from pathlib import Path
import argparse
import ctypes
import hashlib
import json
import os
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def run(args, **kwargs):
    result = subprocess.run([str(arg) for arg in args], text=True, capture_output=True, **kwargs)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    if result.stdout.strip():
        print(result.stdout.strip(), flush=True)


def windows_args(command):
    if os.name != 'nt':
        return shlex.split(command)
    count = ctypes.c_int()
    parse = ctypes.windll.shell32.CommandLineToArgvW
    parse.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    parse.restype = ctypes.POINTER(ctypes.c_wchar_p)
    args = parse(command, ctypes.byref(count))
    try:
        return [args[i] for i in range(count.value)]
    finally:
        ctypes.windll.kernel32.LocalFree(ctypes.cast(args, ctypes.c_void_p))


def idf_syntax(database_path):
    database = json.loads(database_path.read_text())
    clangs = sorted(Path('C:/Espressif/tools/esp-clang').glob('*/esp-clang/bin/clang.exe'))
    if not clangs:
        raise RuntimeError('Installed ESP32 Clang was not found.')
    libc_include = Path('C:/Espressif/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/picolibc/include')
    for filename in ('motor_control.c', 'midi_link.c', 'station_example_main.c', 'excitation.c', 'web/web_server.c', 'web/web_motor.c'):
        entry = next(item for item in database if Path(item['file']).name == Path(filename).name)
        original = entry.get('arguments') or windows_args(entry['command'])
        flags = []
        index = 1
        while index < len(original):
            flag = original[index]
            if flag in ('-I', '-isystem', '-D', '-include'):
                flags.extend(original[index:index + 2]); index += 2; continue
            if flag.startswith(('-I', '-D', '-std=', '-Wno-')):
                flags.append(flag)
            index += 1
        run([clangs[-1], '--target=xtensa-esp-elf', '-mcpu=esp32', '-ffreestanding',
             '-isystem', libc_include, '-I', ROOT / 'main', '-Wall', '-Wextra', '-Werror', *flags,
             '-Wno-unknown-warning-option', '-fsyntax-only', ROOT / 'main' / filename])
        print(f'ESP32/IDF syntax passed: {filename}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', type=Path)
    parser.add_argument('--zig', type=Path)
    parser.add_argument('--node', type=Path)
    parser.add_argument('--c-only', action='store_true', help='Run C tests in WSL; run UI tests with Windows Node separately.')
    parser.add_argument('--idf-compile-commands', type=Path)
    parser.add_argument('--idf-only', action='store_true')
    args = parser.parse_args()
    if args.idf_only:
        if not args.idf_compile_commands:
            parser.error('--idf-only requires --idf-compile-commands')
        idf_syntax(args.idf_compile_commands)
        return
    baseline = json.loads((ROOT / 'BASELINE.json').read_text())
    for name in ('axis_control.c', 'axis_control.h', 'encoder.c', 'encoder.h',
                 'saved_positions.c', 'saved_positions.h'):
        digest = hashlib.sha256((ROOT / 'main' / name).read_bytes()).hexdigest()
        if digest != baseline['sha256_before_midi_integration'][name]:
            raise RuntimeError(f'Protected axis/encoder/saved-position source changed: {name}')
    if (ROOT / 'main/setup_credentials.h').exists():
        raise RuntimeError('Keep private credentials in the separate build stage.')
    print('Six axis/encoder/saved-position files still match the dev17 baseline.', flush=True)
    work = ROOT / 'tests/.tmp'
    work.mkdir(parents=True, exist_ok=True)
    compiler = [args.zig, 'cc'] if args.zig else [args.cc or shutil.which('cc') or shutil.which('gcc')]
    if not compiler[0]:
        raise RuntimeError('Pass --cc PATH or --zig PATH to execute the C tests.')
    env = os.environ.copy()
    cache = args.zig.resolve().parent / '.test-cache' if args.zig else work / '.cc-cache'
    cache.mkdir(exist_ok=True)
    env['ZIG_GLOBAL_CACHE_DIR'] = str(cache)
    env['ZIG_LOCAL_CACHE_DIR'] = str(cache / 'local')
    for name, sources, includes in (
        ('midi_protocol', [ROOT / 'tests/test_midi_protocol.c', ROOT / 'main/midi_protocol.c'], []),
        ('midi_service', [ROOT / 'tests/test_midi_service.c', ROOT / 'main/axis_control.c', ROOT / 'main/midi_protocol.c'], ['-I', ROOT / 'tests/service_fakes', '-I', ROOT / 'tests/fakes']),
        ('midi_motion', [ROOT / 'tests/test_midi_motion.c', ROOT / 'main/axis_control.c',
                         ROOT / 'main/midi_protocol.c'], ['-I', ROOT / 'tests/fakes']),
    ):
        executable = work / (name + ('.exe' if os.name == 'nt' else ''))
        run([*compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', *includes,
             '-I', ROOT / 'main', *sources, *([ROOT / 'tests/excitation_stub.c'] if includes else []), '-o', executable], env=env)
        run([executable])
    if args.c_only:
        return
    node = args.node or shutil.which('node')
    if not node:
        raise RuntimeError('Pass --node PATH for the UI JavaScript check.')
    run([node, '-e', r'''
const fs = require('node:fs');
const vm = require('node:vm');
const page = fs.readFileSync(process.argv[1], 'utf8');
let scripts = 0;
for (const match of page.matchAll(/<script\b[^>]*>([\s\S]*?)<\/script>/gi)) {
  new vm.Script(match[1], {filename: 'setup_page.html:script-' + (++scripts)});
}
if (scripts !== 2) throw Error('Expected both phone scripts.');
console.log('Both phone JavaScript blocks passed syntax checks.');
''', ROOT / 'main/setup_page.html'])
    run([node, ROOT / 'tests/test_midi_ui.js'])
    if args.idf_compile_commands:
        idf_syntax(args.idf_compile_commands)


if __name__ == '__main__':
    main()
