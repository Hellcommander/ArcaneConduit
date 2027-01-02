"""Offline check of Starfield 1.16.244 melee bindings. No game launch."""
from pathlib import Path
import re
import struct
import sys
import pefile

root = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(root / 'SFCoreFixes/tools/re'))
from versionlib import load

ids, _ = load(root / 'Data/SFSE/Plugins/versionlib-1-16-244-0.bin')
exe = pefile.PE(str(root / 'Starfield.exe'), fast_load=True)
src = root / 'ArcaneConduit/MadScience/plugins/ArcaneConduit/src'
header = (src / 'NativeMelee.h').read_text()
owner = (src / 'Aetherguard.cpp').read_text()
controller = owner.split('bool DriveBlade(', 1)[1].split('void ApplyContact(', 1)[0]

def require(ok, what):
    if not ok:
        raise RuntimeError(what)

def call(source, offset, dest):
    at = ids[source] + offset
    opcode, rel = struct.unpack('<Bi', exe.get_data(at, 5))
    require(opcode == 0xe8 and at+5+rel == ids[dest], f'{source}+{offset:x} -> {dest}')
    print(f'ID {source} + 0x{offset:X} calls ID {dest}')

for name, ident in [('slotLookup',63537), ('itemLookup',63538), ('stackRead',48517),
                    ('lookup', 101697), ('impact', 101670), ('construct',104838),
                    ('cleanup',104840), ('builder',104846), ('dispatch',99967)]:
    text = header.split(name+'{', 1)[1].split('};', 1)[0]
    expected = bytes(int(n, 16) for n in re.findall(r'0x[0-9a-fA-F]+', text))
    require(len(expected) == 24 and exe.get_data(ids[ident], 24) == expected, name)
    require(f'TryID({ident},' in header, name)
    print(f'{name} ID {ident} prologue matches')

# Both non-projectile branches explicitly pass null in the fourth register.
for offset, args in [(0x554, '4533c9448bc7488bd3498bce'), (0x597, '4533c9448bc7498bd7')]:
    expected = bytes.fromhex(args)
    require(exe.get_data(ids[101669]+offset-len(expected), len(expected)) == expected,
            'Melee call arguments changed')
    call(101669, offset, 101670)
call(101670, 0x190, 101697)  # equipped instance
call(101670, 0x61b, 104846)  # HitData population
site = header.split('> site{',1)[1].split('};',1)[0]
expected = bytes(int(n,16) for n in re.findall(r'0x[0-9a-fA-F]+',site))
require(len(expected)==11 and exe.get_data(ids[101670]+0x61b,11)==expected and
        exe.get_data(ids[101670]+0x607,5)==bytes.fromhex('c644242801'),
        'Rigid strike hook or melee flag changed')
require('adjusted.scale(request->factor)' in header and 'NativeMelee::bindRigid()' in owner and
        'kit.stats.leftPrimary,impact,point' in controller,'Rigid strike lost physics handoff')
print('Rigid impact builder call site and melee flag verified.')
call(104846, 0x449, 101703)
call(101703, 0x23, 63537)
call(101703, 0x8e, 63538)
call(101703, 0xbf, 48517)
site = header.split('stackSite{',1)[1].split('};',1)[0]
require(exe.get_data(ids[104846]+0x444,10)==bytes(int(n,16) for n in re.findall(r'0x[0-9a-fA-F]+',site))
        and ids[101703]==0x1985950,'Melee stack call changed')
require(exe.get_data(ids[104846]+0x331,6)==bytes.fromhex('899fdc000000'),
        'HitData equip index moved')
require('contact.build(&hit,actor,target,&held,index,true)' in header and
        'hit.read<unsigned>(0xdc)!=index' in header,'Wrong native slot')
call(101670, 0x893, 99967)   # target hit processing
call(101670, 0x2b6, 104838)
call(101670, 0xd90, 104840)
# The native melee function loads the singleton immediately before dispatch.
end = ids[101670]+0x893
load = exe.get_data(end-7,7)
require(load[:3]==bytes.fromhex('48 8b 0d') and
        end+struct.unpack('<i',load[3:])[0]==ids[883606]==0x5e71728, 'Queue mismatch')
# Native damage scaling covers exactly eight amounts. Verify the operands
# so an update cannot silently shift the block fraction or pointer fields.
scale = exe.get_data(ids[104846]+0x96c, 0x50)
for op in ['c5e8598790000000','c5ea598fa0000000','c5ea598fb4000000',
           'c5ea5987bc000000','c5ea598fc0000000']:
    require(bytes.fromhex(op) in scale, 'Unexpected damage scaling operand '+op)
print('Explicit weapon builder, hit lifetime, queue singleton and scale operands verified.')
for offset in [0x552, 0x72c, 0x7dc]:
    call(104846, offset, 67378)  # perk entry points
require('bladeWeapon.dispatch(' in controller and 'Kinetics::ApplyPressure' not in controller
        and 'ModActorValue' not in controller, 'Unexpected direct damage path')
print('Static melee path verified. Live damage and conditional effects require runtime testing.')
