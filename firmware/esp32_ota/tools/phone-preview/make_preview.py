"""Build a standalone, no-network preview from the real embedded phone page."""
import argparse
import re
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
INTRO = '''
<aside id="demo-guide" aria-label="Offline demonstration">
  <strong>OFFLINE DEMO · No hardware connected</strong>
  <p>This is the actual __DEMO_VERSION__ phone page with simulated replies and movement.
     It cannot contact or move your instrument. Motion timing and stopping
     accuracy here are illustrative, not predictions.</p>
  <details><summary>Try the two-note workflow</summary>
    <ol>
      <li>Enable the controls under Motor control.</li>
      <li>Under Choose a position, enter <b>580</b> and tap Move to position.</li>
      <li>Wait for movement to finish, then save the current position as Note 1.</li>
      <li>Move to <b>1740</b>, wait, and save the current position as Note 2.</li>
      <li>Use Go to Note 1 and Go to Note 2. Stop cancels a move.</li>
      <li>Try Calibrate travel: the demo finds both ends, then returns to 1163
          (the middle of this example's 0–2327 range). Your saved notes remain.</li>
      <li>Reload this page: the demo notes remain if browser storage is available.
          Controls always need to be enabled again.</li>
    </ol>
    <p>The real board uses the range measured during its latest calibration;
       2327 is an example here, not a fixed travel limit.</p>
  </details>
  <details><summary>When we're back: five checks on the real instrument</summary>
    <ol>
      <li><b>Install and confirm __DEMO_VERSION__.</b> Turn motor power off for installation.
          Once the mechanism is clear, restore motor power for the supervised tests.
          An enabled startup-calibration setting survives the update.</li>
      <li><b>Check calibration.</b> Confirm it finds both physical ends and finishes
          at roughly half the newly measured maximum (within ±10 counts).
          Confirm the carriage looks physically centered.</li>
      <li><b>Save two positions.</b> Choose two interior positions, save Note 1 and
          Note 2, and go between them three times. Each stop should be within
          ±10 counts; check the physical return points too.</li>
      <li><b>Check Stop.</b> During a Go command, tap Stop. Confirm drive cuts off
          and another move requires re-enabling the controls. Some coasting is possible.</li>
      <li><b>Check persistence.</b> Clear the mechanism, power-cycle, allow startup
          calibration to finish, and verify both notes are still saved and usable.
          Record the new maximum and actual counts at each note.</li>
    </ol>
    <p>These physical checks are still pending. The offline demo cannot verify
       wiring, motor behavior, backlash, endpoint detection or flash persistence.</p>
  </details>
  <p id="demo-storage"></p>
  <button id="demo-reset" type="button">Reset demo notes and position</button>
</aside>
'''
STYLE = '''
<style>
#demo-guide { border: 2px solid #c58b24; border-radius: 14px; padding: 20px;
  margin-bottom: 24px; background: #fff4d9; }
#demo-guide > strong { color: #774500; }
#demo-guide p, #demo-guide li { font-size: .95rem; }
#demo-guide details { margin-top: 14px; }
#demo-guide li { margin: 10px 0; }
#demo-reset { background: #765112; }
</style>
'''

def build(output):
    html = (PROJECT / 'main/setup_page.html').read_text(encoding='utf-8')
    sim = (Path(__file__).with_name('simulation.js')).read_text(encoding='utf-8')
    version = re.search(r'set\(PROJECT_VER \"([^\"]+)\"\)', (PROJECT/'CMakeLists.txt').read_text()).group(1)
    assert html.count('<script>') == 1, 'Expected the embedded page to have one app script'
    assert '</script' not in sim.lower(), 'Unsafe script delimiter in simulator'
    html = html.replace('<title>Instrument control</title>', '<title>Offline demo | Instrument control</title>')
    html = html.replace('</head>', STYLE + '</head>', 1)
    html = html.replace('<body>', '<body>' + INTRO, 1)
    html = html.replace('<script>', '<script>\n' + sim + '\n</script>\n<script>', 1)
    html = html.replace('__DEMO_VERSION__', version)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(html, encoding='utf-8', newline='\n')
    print(output)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    build(parser.parse_args().output.resolve())
