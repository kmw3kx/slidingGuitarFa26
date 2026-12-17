"""Run candidate C suites with --cc or an installed Windows --dll libtcc, plus UI tests."""
import argparse
import ctypes
from pathlib import Path
import shutil
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[1]
CASES = [
    ('calibration', ['tests/test_calibration.c','main/calibration.c','main/calibration_store.c',
                     'main/saved_positions.c','main/servo_travel.c','main/strum_storage.c','main/strum_tuning.c'], ['tests/stubs']),
    ('rail_controller', ['tests/test_rail_controller.c','main/rail_controller.c','main/axis_control.c'], ['tests/stubs']),
    ('music_modules', ['tests/test_music_modules.c','main/music_scheduler.c','main/servo_motion.c','main/strum_tuning.c'], ['tests/stubs']),
    ('servo_bank_storage', ['tests/test_servo_bank_storage.c','main/strum_storage.c','main/strum_tuning.c','main/servo_travel.c'], ['tests/stubs']),
    ('shared_access', ['tests/test_shared_access.c'], ['tests/access_fakes', 'tests/upload_fakes', 'tests/excitation_fakes', 'tests/fakes']),
    ('servo_travel', ['tests/test_servo_travel.c', 'main/servo_travel.c'], ['tests/stubs']),
    ('wifi_interfaces', ['tests/test_wifi_interfaces.c', 'main/wifi_interfaces.c'], ['tests/network_fakes', 'tests/excitation_fakes', 'tests/fakes']),
    ('firmware_upload', ['tests/test_firmware_upload.c'], ['tests/upload_fakes', 'tests/excitation_fakes', 'tests/fakes']),
    ('strum', ['tests/test_strum.c', 'main/strum_tuning.c'], ['tests/stubs']),
    ('strum_storage', ['tests/test_strum_storage.c', 'main/strum_storage.c', 'main/strum_tuning.c'], ['tests/stubs']),
    ('feedback_correction', ['tests/test_feedback_correction.c', 'main/axis_control.c'], ['tests/stubs']),
    ('music_transport', ['tests/test_music_transport.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/fakes']),
    ('musical_clock', ['tests/test_musical_clock.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/fakes']),
    ('axis', ['tests/test_axis.c', 'main/axis_control.c'], ['tests/stubs']),
    ('saved_positions', ['tests/test_saved_positions.c', 'main/saved_positions.c'], ['tests/stubs']),
    ('motor', ['tests/test_motor.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/stubs']),
    ('protocol', ['tests/test_midi_protocol.c', 'main/midi_protocol.c'], []),
    ('midi_motion', ['tests/test_midi_motion.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/fakes']),
    ('midi_service', ['tests/test_midi_service.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/service_fakes', 'tests/fakes']),
    ('chord_pair', ['tests/test_chord_pair.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/fakes']),
    ('servo_playback', ['tests/test_servo_playback.c', 'main/axis_control.c', 'main/midi_protocol.c', 'tests/excitation_stub.c', 'tests/servo_travel_stub.c', 'main/strum_tuning.c'], ['tests/fakes']),
    ('excitation', ['tests/test_excitation.c', 'tests/servo_travel_stub.c'], ['tests/excitation_fakes', 'tests/fakes']),
]
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll', type=Path)
    parser.add_argument('--cc')
    parser.add_argument('--node', default=shutil.which('node'))
    args=parser.parse_args()
    if not args.dll and not args.cc: parser.error('Pass --cc or --dll')
    if args.dll:
        tcc=ctypes.CDLL(str(args.dll.resolve()))
        tcc.tcc_new.restype=ctypes.c_void_p
        for name, argtypes in {
            'tcc_delete':[ctypes.c_void_p], 'tcc_set_lib_path':[ctypes.c_void_p,ctypes.c_char_p],
            'tcc_set_options':[ctypes.c_void_p,ctypes.c_char_p], 'tcc_set_output_type':[ctypes.c_void_p,ctypes.c_int],
            'tcc_add_include_path':[ctypes.c_void_p,ctypes.c_char_p], 'tcc_add_file':[ctypes.c_void_p,ctypes.c_char_p],
            'tcc_run':[ctypes.c_void_p,ctypes.c_int,ctypes.POINTER(ctypes.c_char_p)],
        }.items(): getattr(tcc,name).argtypes=argtypes
    with tempfile.TemporaryDirectory(prefix='servo-tests-') as tmp:
        for name, sources, includes in CASES:
            if name in ('music_transport','musical_clock','motor','midi_motion','midi_service','chord_pair','servo_playback'):
                sources=sources+['main/music_scheduler.c','main/servo_motion.c','main/rail_controller.c']
            if name in ('saved_positions','servo_bank_storage','strum_storage','servo_travel'):
                sources=sources+['main/calibration_store.c']
                if 'main/strum_tuning.c' not in sources: sources=sources+['main/strum_tuning.c']
            includes=includes+['main','tests']
            sources=sources+['main/servo_channel.c']
            if args.dll:
                state=tcc.tcc_new()
                if not state: raise RuntimeError('Compiler unavailable')
                try:
                    tcc.tcc_set_lib_path(state,str(args.dll.resolve().parent).encode())
                    tcc.tcc_set_options(state,b'-Wall -Werror')
                    if tcc.tcc_set_output_type(state,1): raise RuntimeError('Compiler unavailable')
                    tcc.tcc_add_include_path(state,str(ROOT/'tests/tcc_fakes').encode())
                    for folder in includes: tcc.tcc_add_include_path(state,str(ROOT/folder).encode())
                    for source in sources:
                        if tcc.tcc_add_file(state,str(ROOT/source).encode()): raise RuntimeError('Compile failed: '+source)
                    argv=(ctypes.c_char_p*2)(name.encode(),None)
                    if tcc.tcc_run(state,1,argv): raise RuntimeError('Test failed: '+name)
                finally: tcc.tcc_delete(state)
            else:
                executable=Path(tmp)/(name+'.exe')
                flags=[flag for folder in includes for flag in ['-I',str(ROOT/folder)]]
                subprocess.run([args.cc,'-std=c11','-Wall','-Wextra','-Werror',*flags,*[str(ROOT/s) for s in sources],'-o',str(executable)],check=True)
                subprocess.run([str(executable)],check=True)
            print('Passed: '+name,flush=True)
    if not args.node: parser.error('Pass --node for UI tests')
    for name in ['test_phone.mjs','test_backing.mjs','test_midi_ui.js','test_strum_ui.js','test_shared_access_ui.js','test_music_ui.js','test_calibration_ui.js']:
        subprocess.run([args.node,str(ROOT/'tests'/name)],check=True)
if __name__=='__main__': main()
