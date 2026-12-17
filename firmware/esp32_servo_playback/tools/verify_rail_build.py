"""Verify the development image against its source and preserved .48, .49 and .50 baselines. No network."""
from pathlib import Path
import hashlib,json
ROOT=Path(__file__).resolve().parents[1]
BASE=ROOT.parent/'esp32_servo_refactor'
STAGE=Path.home()/'AppData/Local/Temp/slideguitar-servo-playback-1.0.52-dev'
OLD=Path.home()/'AppData/Local/Temp/slideguitar-servo-rail-1.0.50'
PLAYBACK_BASE=ROOT.parent/'esp32_servo_rail'
def sha(data):return hashlib.sha256(data).hexdigest()
def main():
    manifest=json.loads((ROOT/'REFACTOR_BASELINE.json').read_text(encoding='utf-8'))
    for name,expected in manifest['source_sha256'].items():
        assert sha((BASE/name).read_bytes())==expected,'Baseline changed: '+name
    image=(STAGE/'build/esp32_ota.bin').read_bytes()
    assert image[48:80].split(bytes([0]))[0]==b'1.0.52-dev'
    files=[p for p in (ROOT/'main').rglob('*') if p.is_file() and p.name!='setup_credentials.h']
    for p in files:assert p.read_bytes()==(STAGE/p.relative_to(ROOT)).read_bytes(),str(p)
    baseline=json.loads((PLAYBACK_BASE/'BUILD_VALIDATION.json').read_text(encoding='utf-8'))
    assert baseline['version']=='1.0.50-dev'
    current={p.relative_to(ROOT).as_posix():sha(p.read_bytes()) for p in files}
    for name,expected in baseline['source_sha256'].items():
        assert sha((PLAYBACK_BASE/name).read_bytes())==expected,name
    previous=json.loads((ROOT/'CALIBRATION_BASELINE.json').read_text(encoding='utf-8'))
    assert previous['version']=='1.0.51-dev'
    hashes=previous['source_sha256']
    additions={'main/'+name for name in ('calibration.c','calibration.h','calibration_panel.js',
               'calibration_store.c','web/web_calibration.c')}
    assert set(current)==set(hashes)|additions
    differences=sorted(name for name,h in current.items() if h!=hashes.get(name))
    expected_changes={'main/'+name for name in ('CMakeLists.txt','motor_control.c','motor_control.h',
        'saved_positions.c','servo_travel.c','setup_page.html','shared_access.c','station_example_main.c',
        'strum_storage.c','web/web_internal.h','web/web_server.c')}
    assert set(differences)==expected_changes|additions,differences
    assets=['setup_page.html','strum_panel.js','shared_access.js','music_panel.js','calibration_panel.js']
    for name in assets:
        data=(ROOT/'main'/name).read_bytes()
        assert data in image,name
        if name not in ('setup_page.html','music_panel.js','calibration_panel.js'):assert data==(BASE/'main'/name).read_bytes(),name
    for name in ['axis_control.c','axis_control.h','encoder.c','excitation.c','strum_tuning.c']:
        assert (ROOT/'main'/name).read_bytes()==(BASE/'main'/name).read_bytes(),name
    assert (STAGE/'build/partition_table/partition-table.bin').read_bytes()==(OLD/'build/partition_table/partition-table.bin').read_bytes()
    equivalent=json.loads((ROOT/'validation/equivalence.json').read_text(encoding='utf-8'))
    assert equivalent['matching_cases']==equivalent['cases']==360 and not equivalent['differences']
    log=(ROOT/'validation/refactor-tests.log').read_text(encoding='utf-8-sig',errors='replace')
    # Windows PowerShell may redirect native output as UTF-16.
    if '\x00' in log:log=(ROOT/'validation/refactor-tests.log').read_text(encoding='utf-16')
    assert log.count('Passed: ')==22 and 'Music UI:' in log and 'Calibration UI:' in log
    rail_manifest=json.loads((ROOT/'RAIL_BASELINE.json').read_text(encoding='utf-8'))
    prior=ROOT.parent/'esp32_servo_scheduler'
    for name,expected in rail_manifest['source_sha256'].items():
        assert sha((prior/name).read_bytes())==expected,'Installed .49 source changed: '+name
    rail_equivalent=json.loads((ROOT/'validation/rail-equivalence.json').read_text(encoding='utf-8'))
    assert rail_equivalent['cases']==rail_equivalent['matching_cases']==48 and not rail_equivalent['differences']
    for name in ['music_scheduler.c','music_scheduler.h','servo_motion.c','servo_motion.h','music_types.h','controller/motor_music.inc','controller/motor_strum.inc']:
        assert (ROOT/'main'/name).read_bytes()==(prior/'main'/name).read_bytes(),name
    import re
    for path in [ROOT/'main/motor_control.c',*(ROOT/'main/controller').glob('*.inc')]:
        text=path.read_text(encoding='utf-8')
        code=re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"', ' ', text, flags=re.S)
        assert not re.search(r'\brail\s*\.|\baxis_(?:move|update|calibrate|stop|trip|init|clear_fault)\s*\(',code),str(path)
    for name in ['music_scheduler.c','music_scheduler.h']:
        assert 'rail_controller' not in (ROOT/'main'/name).read_text(encoding='utf-8')
    rail_changed=[p.relative_to(ROOT).as_posix() for p in files if (prior/p.relative_to(ROOT)).exists() and p.read_bytes()!=(prior/p.relative_to(ROOT)).read_bytes()]
    rail_added=[p.relative_to(ROOT).as_posix() for p in files if not (prior/p.relative_to(ROOT)).exists()]
    changed=[p.relative_to(ROOT).as_posix() for p in files if (BASE/p.relative_to(ROOT)).exists() and p.read_bytes()!=(BASE/p.relative_to(ROOT)).read_bytes()]
    added=[p.relative_to(ROOT).as_posix() for p in files if not (BASE/p.relative_to(ROOT)).exists()]
    report=dict(version='1.0.52-dev',baseline='1.0.48-servo',application_bytes=len(image),application_sha256=sha(image),
        elf_sha256=image[176:208].hex(),source_sha256={p.relative_to(ROOT).as_posix():sha(p.read_bytes()) for p in files},
        staged_main_files_exact=len(files),unchanged_ui_assets=assets[1:3],calibration_baseline=previous['version'],changed_from_calibration_baseline=differences,embedded_assets_exact=True,partition_table_unchanged=True,
        c_suites=22,js_suites=7,differential_cases=360,differential_cases_matched=360,baseline_files_unchanged=len(manifest['source_sha256']),
        changed_existing_files=changed,added_files=added,rail_changed_files=rail_changed,rail_added_files=rail_added,rail_baseline='1.0.49-dev',rail_differential_cases=48,rail_differential_cases_matched=48,installed_baseline_files_unchanged=len(rail_manifest['source_sha256']),flashed=False,hardware_tested=False,
        status='Calibration backup, restore and reset. Unflashed. No physical tests.')
    for name in ['BUILD_VALIDATION.json','validation/build.json']:(ROOT/name).write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:report[k] for k in ['version','application_bytes','application_sha256','staged_main_files_exact','baseline_files_unchanged','flashed']}))
if __name__=='__main__':main()
