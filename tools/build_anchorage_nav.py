"""Build the optional Chaos Anchorage receiver and travel power without renumbering the main master."""
from pathlib import Path
import struct

from chaos_anchorage import pack_vmad
from sfform import Form, quest, mgef, spel, alch
from sfplugin import Sub, build_group, build_tes4, iter_records, local_form_id

OUT = Path(__file__).resolve().parents[2] / 'Build/Data/ArcaneConduit_Anchorage.esm'
# Conduit is a small master. The guide resolves its marker through the native
# bridge at runtime. All external record references here are vanilla.
MASTERS = ['Starfield.esm']


def fid(i):
    return local_form_id(len(MASTERS), i, small=True)


def menu(i, name, description, labels):
    f = Form('MESG', fid(i), edid='Arc_Anchorage_' + name)
    f.string('DESC', description)
    f.string('FULL', 'Chaos Anchorage')
    f.u32('INAM', 0)
    f.u32('DNAM', 1)
    f.u32('BNAM', 0xffffffff)
    for label in labels:
        f.string('ITXT', label)
    return f.build()


def effect(i, name, title):
    fx = mgef('Arc_MGEF_' + name, fid(i), full=title, desc=title, archetype=1,
              casting_type=1, delivery_type=0, dual_casting_scale=1., flags=0x1000)
    fx.subs.insert(1, Sub(b'VMAD', pack_vmad('arc_riftwarp')))
    fx.sync()
    return fx


def discovery():
    q = quest('Arc_Quest_AnchorageSignal', fid(0x800), vmad=pack_vmad('arc_anchorageguide'), priority=30)
    q.subs.insert(2, Sub(b'FULL', b'The Wandering Signal\0'))
    idx = next(i for i, sub in enumerate(q.subs) if sub.tag == b'NEXT')
    # Standard miscellaneous quest category and faction type, as in MQ_TutorialQuest_Misc06.
    q.subs[idx:idx] = [Sub(b'QTYP', struct.pack('<I', 0x475f8)), Sub(b'FTYP', struct.pack('<I', 0x546e1))]
    for number, text in [(10, 'Use the Anchorage Receiver in Aid to decode the signal'),
                         (20, 'Travel to Chaos Anchorage near Sol')]:
        q.subs[-1:-1] = [Sub(b'QOBJ', struct.pack('<H', number)), Sub(b'FNAM', bytes(4)),
                         Sub(b'NNAM', text.encode() + b'\0')]
    q.sync()
    return q


def build():
    scanner = effect(0x801, 'AnchorageReceiver', 'Decode the signal')
    warp = effect(0x802, 'AnchoragePower', 'Rift Warp')
    receiver = alch('Arc_Aid_AnchorageReceiver', fid(0x803), full='Anchorage Receiver',
                    desc='Reusable. Plot a course to the wandering star or return to Mars in Sol.',
                    effect=scanner.form_id, weight=0., flags=0, duration=1)
    power = spel('Arc_Power_RiftWarp', fid(0x804), full='Rift Warp',
                 desc='Open a lane to Chaos Anchorage aboard your undocked home ship in orbit. Requires Arcane Essence.',
                 effect=warp.form_id, duration=1, keywords=[0x2C5A61, 0x1EC4E4, 0x1FD3D3],
                 equip_type=0x13F43, delivery=0, spit_flags=0x80001)
    buttons = ('Plot Chaos Anchorage', 'Return to Sol', 'Read signal', 'Close')
    menus = [
        menu(0x805, 'Route', 'A repeating gravity pulse leads to a wandering star near Sol. Replot after each Lockdown. Rift Warp is a Starborn shortcut. Normal grav jumps need no power.', buttons),
        menu(0x806, 'Sense', 'Your ship answers the pulse. It remembers the gravity of its nursery and can find it again each time the star moves.', ('Follow the home signal', *buttons[1:3], 'Gravitational rift (250 ship essence)', 'Close')),
        menu(0x807, 'Confirm', 'Open a rift to Chaos Anchorage with your home ship? This consumes Arcane Essence.', ('Cancel', 'Open rift')),
        menu(0x808, 'Gravity', 'Let your living ship fold space back to Chaos Anchorage? This uses 250 of its own essence. Your personal reserve is untouched.', ('Cancel', 'Open gravitational rift'))]
    groups = [(b'MGEF', [scanner, warp]), (b'SPEL', [power]), (b'ALCH', [receiver]),
              (b'QUST', [discovery()]), (b'MESG', menus)]
    body = b''.join(build_group(tag, b''.join(r.encode() for r in records)) for tag, records in groups)
    header = build_tes4(masters=MASTERS, record_count=10, next_object_id=0x809, small=True,
                        author='ArcaneConduit', description='The Wandering Signal')
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(header + body)
    assert header.count(b'MAST') == 1 and b'Starfield.esm\0' in header
    records = {r.form_id: r for r in iter_records(OUT) if r.form_id}
    assert set(records) == set(map(fid, range(0x800, 0x809)))
    for item, fx in ((receiver, scanner), (power, warp)):
        assert records[item.form_id].sub(b'EFID') == struct.pack('<I', fx.form_id)
    assert [s.data for s in records[fid(0x800)].subs if s.tag == b'QOBJ'] == [b'\x0a\0', b'\x14\0']
    print(OUT, 'verified 9 records')


if __name__ == '__main__':
    build()
