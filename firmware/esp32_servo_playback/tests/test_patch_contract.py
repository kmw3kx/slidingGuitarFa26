"""Check the actual candidate patch wires and simulate only their MIDI control path."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
PATCHES = ROOT.parents[1] / 'plugdata/counts_protocol_dev20'


def graph(filename):
    objects, edges = [], []
    for line in (PATCHES / filename).read_text(encoding='utf-8').splitlines():
        if line.startswith('#X connect '):
            edges.append(tuple(map(int, re.findall(r'\d+', line))))
        elif re.match(r'#X (obj|floatatom|msg|text|symbolatom|listbox) ', line):
            if line.startswith('#X obj '):
                objects.append(' '.join(line.rstrip(';').split()[4:]))
            elif line.startswith('#X floatatom '):
                objects.append('number')
            else:
                objects.append('non_midi_object')
    for source, outlet, target, inlet in edges:
        assert 0 <= source < len(objects) and 0 <= target < len(objects)
        assert outlet >= 0 and inlet >= 0
    return objects, edges


def path_to(objects, edges, start, destination):
    paths = []
    def visit(node, chain):
        if node in chain:
            return
        chain = [*chain, node]
        if node == destination:
            paths.append(chain)
            return
        for source, outlet, target, inlet in edges:
            if source == node and outlet == 0 and inlet == 0:
                visit(target, chain)
    visit(start, [])
    assert len(paths) == 1, f'Expected one live path, got {paths}'
    return paths[0]


def send(objects, chain, value, changes):
    channel = None
    for node in chain:
        operation = objects[node]
        if operation.startswith('bendin ') or operation in ('f', 'number', 't f'):
            continue
        if operation == 'change':
            if value == changes.get(node, 0):
                return None
            changes[node] = value
        elif operation == '- 8192':
            value -= 8192
        elif operation.startswith('pack f '):
            channel = int(operation.split()[2])
        elif operation.startswith('bendout '):
            channel = channel or int(operation.split()[1])
            value = int(value) + 8192
            assert 0 <= value <= 16383
            return channel, value
        else:
            raise AssertionError(f'Unexpected MIDI-path operation: {operation}')
    raise AssertionError('Path did not end in bendout')


pc, pc_edges = graph('MidiDebug_counts.pd')
daisy, daisy_edges = graph('NotchedPassthru_counts.pd')
pc_target = path_to(pc, pc_edges, 78, 81)  # Stored channel-3 destination, sent by its bang.
daisy_target = path_to(daisy, daisy_edges, 58, 55)
daisy_feedback = path_to(daisy, daisy_edges, 50, 51)
assert [pc[index] for index in pc_target] == ['f', '- 8192', 'pack f 3', 'bendout 3']
assert [daisy[index] for index in daisy_target] == ['bendin 3', 't f', 'number', '- 8192', 'pack f 1', 'bendout 1']
assert [daisy[index] for index in daisy_feedback] == ['bendin 1', 'change', 'number', '- 8192', 'pack f 2', 'bendout 2']
assert (79, 0, 78, 0) in pc_edges  # Button really reaches the stored destination.
assert (75, 0, 78, 1) in pc_edges  # Slider updates the cold storage inlet.

# Every position in the GUI range survives both conversions exactly.
for count in range(2501):
    channel, wire = send(pc, pc_target, count, {})
    assert channel == 3 and wire == count
    assert send(daisy, daisy_target, wire, {}) == (1, count)

# A repeated button press and the initial zero request both pass the target branch.
state = {}
for count in (0, 1000, 1000, 2080, 0):
    _, wire = send(pc, pc_target, count, {})
    assert send(daisy, daisy_target, wire, state) == (1, count)

# Feedback preserves exact counts and retains Bob's change-only behavior.
state = {}
assert send(daisy, daisy_feedback, 1121, state) == (2, 1121)
assert send(daisy, daisy_feedback, 1121, state) is None
assert send(daisy, daisy_feedback, 0, state) == (2, 0)
print('Patch contract passed: actual wires, 2501 destinations, repeated/zero commands and measured feedback.')
