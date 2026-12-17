"""Run hardware-free regression tests with a C11 compiler (e.g. inside WSL)."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='slideguitar-tests-') as tmp:
    for name, source in [('axis', 'axis_control'), ('saved_positions', 'saved_positions'), ('motor', 'axis_control')]:
        binary = str(Path(tmp) / name)
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(root/'tests/stubs'), '-I', str(root/'main'), str(root/'tests'/('test_'+name+'.c')), str(root/'main'/(source+'.c')), str(root/'main/midi_protocol.c'), *([str(root/'tests/excitation_stub.c')] if name == 'motor' else []), '-o', binary], check=True)
        subprocess.run([binary], check=True)
