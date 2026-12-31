#!/usr/bin/env python3
"""
games/bw2/world/battle_spots.py -- Black 2's battle spot table.

tools/battle_spots.py with Black 2's archives, script commands and zone
header.  Most rows are on Auto: the table gives the search its wild areas and
its trainers' places.
SCENE_PLACES holds two of the fights whose script nobody stands on; the others
start at the way in.

  gen --data DIR    build battle_spots.tsv and its .inc from the extracted
                    ROM (DIR holds a/0/0/8 and the rest); rows already in the
                    table keep their placement
  merge FILE, inc   as tools/battle_spots.py
"""

import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', '..', 'tools'))
import battle_spots as base  # noqa: E402

base.TABLE = os.path.join(HERE, 'battle_spots.tsv')
base.INC = os.path.join(HERE, '..', 'ui', 'sets', 'backdrop', 'own', 'battle_spots_tsv.inc')
base.SOURCE = 'games/bw2/world/battle_spots.py'
base.GYMS = {}              # a leader is a character whose script starts a fight: a story row
base.STRAY_TRAINERS = set()
base.WFBC = {}
base.WFBC_WILD = set()
base.CATCH_LESSON = {}
base.SCENE_PLACES = {
    # a Pokemon that stands on the map and is fought by another script than its own
    'T365.s6': (468, 170, 1, None),     # Route 11: Virizion (object 0)
    'T584.s3': (41, 35, 1, None),       # Nature Preserve: Haxorus (object 1)
}
base.STORY_PHANTOMS = set()
# rooms whose trainers are drawn by lot: one place for every fight in the room (a row without a trainer's number)
ANY_TRAINER = {480: 'White Treehollow', 482: 'White Treehollow', 485: 'White Treehollow', 487: 'White Treehollow',
               492: 'White Treehollow'}
# the script commands' numbers (ov012's table): 0x85, 0x86 and 0x94 are Black's
base.WILD_BATTLE = {0x174, 0x297}   # StartScriptedWildBattle, StartWildBattleEx


class Black2(base.Rom):
    def __init__(self, root):
        def arc(p):
            return base.narc(os.path.join(root, 'a', *p.split('/')))

        self.zh = arc('0/1/2')[0]
        self.mats = arc('0/0/9')
        self.chunks = arc('0/0/8')
        self.events = arc('1/2/6')
        self.trdata = arc('0/9/1')
        self.scripts = arc('0/5/6')
        msgs = arc('0/0/2')
        self.places = base.msg_bank(msgs[109])
        self.classes = base.msg_bank(msgs[383])
        self.species = base.msg_bank(msgs[90])
        self.wfbc = []
        self.nzones = len(self.zh) // 48

    def zone(self, z):
        # the encounter table is the low 13 bits here
        h = super().zone(z)
        enc = struct.unpack_from('<H', self.zh, z * 48 + 0x14)[0] & 0x1FFF
        h['encount'] = 0xFFFF if enc == 0x1FFF else enc
        return h

    def tiles(self, z):
        # Route 4 is two zones, one for each game (326, 551); the big grid's
        # cells name the first alone, and a zone no cell names has the cells
        # of the one its people and doors stand among
        m = self.mats[self.zone(z)['matrix']]
        w, h = struct.unpack_from('<HH', m, 4)
        if struct.unpack_from('<H', m, 0)[0] == 1:
            zones = struct.unpack_from('<%dI' % (w * h), m, 8 + 4 * w * h)
            npcs, warps = self.event_file(z)
            if z not in zones and warps:
                return super().tiles(zones[warps[0][1] // 32 * w + warps[0][0] // 32])
        return super().tiles(z)


base.Rom = Black2
_analyse = base.analyse


def analyse(rom):
    rows = _analyse(rom)
    for z, name in sorted(ANY_TRAINER.items()):
        px, pz = base.tile_center((6, 6))
        rows.append(dict(id='T%d.any' % z, kind='T', zone=z, label='%s: any trainer' % name, tx=6, tz=6, dir=1, range=0,
                         px=px, pz=pz, pf=0, mode='auto', db=0))
    return rows


base.analyse = analyse

if __name__ == '__main__':
    base.main()
