"""Compare observable traces from frozen .49 and the refactor; no board or network access."""
from pathlib import Path
import argparse,ctypes,hashlib,json,tempfile
ROOT=Path(__file__).resolve().parents[1]
BASE=ROOT.parent/'esp32_servo_scheduler'
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll',type=Path,required=True)
    args=parser.parse_args()
    manifest=json.loads((ROOT/'RAIL_BASELINE.json').read_text(encoding='utf-8'))
    for name,expected in manifest['source_sha256'].items():
        assert hashlib.sha256((BASE/name).read_bytes()).hexdigest()==expected,'Baseline changed: '+name
    lib=ctypes.CDLL(str(args.dll.resolve()));lib.tcc_new.restype=ctypes.c_void_p
    for name,types in {'tcc_delete':[ctypes.c_void_p],'tcc_set_lib_path':[ctypes.c_void_p,ctypes.c_char_p],
        'tcc_set_options':[ctypes.c_void_p,ctypes.c_char_p],'tcc_set_output_type':[ctypes.c_void_p,ctypes.c_int],
        'tcc_add_include_path':[ctypes.c_void_p,ctypes.c_char_p],'tcc_add_file':[ctypes.c_void_p,ctypes.c_char_p],
        'tcc_run':[ctypes.c_void_p,ctypes.c_int,ctypes.POINTER(ctypes.c_char_p)]}.items():getattr(lib,name).argtypes=types
    results=[]
    for baseline in [True,False]:
        project=BASE if baseline else ROOT;state=lib.tcc_new();assert state
        output=ROOT/'validation'/('rail-baseline.trace' if baseline else 'rail-refactor.trace')
        try:
            lib.tcc_set_lib_path(state,str(args.dll.resolve().parent).encode())
            lib.tcc_set_options(state,('-Wall -Werror'+(' -DTRACE_BASELINE' if baseline else '')).encode())
            assert lib.tcc_set_output_type(state,1)==0
            for folder in ['tests/tcc_fakes','tests/stubs','main','tests']:
                lib.tcc_add_include_path(state,str(project/folder).encode())
            sources=[ROOT/'tests/test_rail_equivalence.c']+[project/n for n in ['main/axis_control.c','main/midi_protocol.c','main/strum_tuning.c','main/servo_channel.c','tests/servo_travel_stub.c','tests/excitation_stub.c','main/music_scheduler.c','main/servo_motion.c']]
            if not baseline:sources += [ROOT/'main/rail_controller.c']
            for source in sources:assert lib.tcc_add_file(state,str(source).encode())==0,str(source)
            argv=(ctypes.c_char_p*3)(b'equivalence',str(output).encode(),None)
            assert lib.tcc_run(state,2,argv)==0
        finally:lib.tcc_delete(state)
        results.append(output.read_bytes())
        print(('Baseline' if baseline else 'Refactor')+' trace captured.',flush=True)
    a,b=(x.decode().splitlines() for x in results)
    differences=[{'case':i,'baseline':x,'refactor':y} for i,(x,y) in enumerate(zip(a,b)) if x!=y]
    assert len(a)==len(b)==48
    report={'baseline':'1.0.49-dev','candidate':'1.0.52-dev','cases':len(a),'matching_cases':len(a)-len(differences),
        'baseline_source_files_unchanged':len(manifest['source_sha256']),'observables':'Every 2 ms: public motor state, actual/requested PWM, output-call counts, tickets/deadlines and API results. Per-case 64-bit rolling digests.',
        'coverage':'Calibration, frozen encoder, read failure, scheduled-calibration cancellation, jog progress/stall/wrong direction/maximum hold, target moves, overshoot correction, PWM failure, Stop/recovery; both encoder signs and two simulated speeds.',
        'differences':differences,'hardware_tested':False}
    (ROOT/'validation/rail-equivalence.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    assert not differences,json.dumps(differences[:3])
    print('All 48 observable traces match .49 exactly; original source hashes unchanged.')
if __name__=='__main__':main()
