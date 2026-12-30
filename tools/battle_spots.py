#!/usr/bin/env python3
"""
tools/battle_spots.py -- the battle spot table of the one-screen battle
backdrop (docs/battle-backdrop.md, engine/world/bmap_spots.c).

Every place a battle can start gets one row:

  T  a trainer: one that sees the player (event type 1, its sight range in
     the NPC record), any character whose script is a trainer's (3000 plus
     the trainer id, whatever its type: Pinwheel Forest's Rangers), a gym
     leader the player talks to, or a character whose
     own script starts a trainer battle (N, the rivals, Team Plasma: the
     zone's script file holds a StartTrainerBattle command, 0x85, in the
     script the character runs).  The battle starts on a tile of its sight
     line or beside it.
  A  a wild area: one patch of encounter tiles (grass, cave floor, sand,
     water; the attribute's encounter flag) in a zone with an encounter
     table.  The battle starts on any tile of the patch.

For each row the tool also works out where a player naturally is when the
battle starts (the "preview" position): a walk over the zone's walk grid from
its entrances (warps and the zone's edges) gives the tile of the sight line
or of the patch that is reached first, and the direction the player came
from.  The spot editor shows the battle there first.

Commands:
  gen   --data DIR        build engine/world/battle_spots.tsv from the
                          extracted ROM (DIR holds a/0/0/8 and the rest);
                          rows already in the table keep their placement
  merge FILE              take the placements of FILE (the spot editor's
                          battle_spots.tsv) into the table
  inc                     write engine/world/battle_spots_tsv.inc (the table
                          as a C string, built into eidos)
  views                   write engine/world/battle_views_tsv.inc from
                          battle_views.tsv (the measured views) and
                          battle_views_use.inc from battle_views_use.tsv
                          (the starts that take one)

gen and merge also write the .inc.
"""

import argparse
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = os.path.join(HERE, '..', 'engine', 'world', 'battle_spots.tsv')
INC = os.path.join(HERE, '..', 'engine', 'world', 'battle_spots_tsv.inc')
VIEWS = os.path.join(HERE, '..', 'engine', 'world', 'battle_views.tsv')
VIEWS_INC = os.path.join(HERE, '..', 'engine', 'world', 'battle_views_tsv.inc')
USE = os.path.join(HERE, '..', 'engine', 'world', 'battle_views_use.tsv')
USE_INC = os.path.join(HERE, '..', 'engine', 'world', 'battle_views_use.inc')

COLUMNS = ['id', 'kind', 'zone', 'label', 'tx', 'tz', 'dir', 'range',
           'rx0', 'rz0', 'rx1', 'rz1', 'px', 'pz', 'pf',
           'mode', 'sx', 'sz', 'angle', 'ax0', 'az0', 'ax1', 'az1', 'ok', 'fl', 'fd', 'iz', 'tid', 'iy', 'ih', 'is', 'it', 'ia',
           'cz', 'cy', 'ch', 'cs', 'ct', 'ca', 'tfx', 'tfy', 'tfz', 'tux', 'tuy', 'tuz', 'vw', 'vm', 'tn', 'tsz', 'tos', 'db', 'al', 'tax', 'tay', 'taz', 'tas']
PLACEMENT = ['mode', 'sx', 'sz', 'angle', 'ax0', 'az0', 'ax1', 'az1', 'ok', 'fl', 'fd', 'iz', 'iy', 'ih', 'is', 'it', 'ia',
             'cz', 'cy', 'ch', 'cs', 'ct', 'ca', 'tfx', 'tfy', 'tfz', 'tux', 'tuy', 'tuz', 'vm', 'tsz', 'tos', 'tax', 'tay', 'taz', 'tas']

WATER = {0x14, 0x17, 0x1C, 0x3D, 0x3E, 0x3F, 0x42, 0x43}
GYMS = {7: 'Striaton Gym', 18: 'Nacrene Gym', 19: 'Nacrene Gym', 29: 'Castelia Gym',
        63: 'Nimbasa Gym', 97: 'Driftveil Gym', 108: 'Mistralton Gym',
        114: 'Icirrus Gym', 121: 'Opelucid Gym'}
STRAY_TRAINERS = {30}
# Black City (Black) and White Forest (White): their residents are not in
# the zone's event file.  The game places them (ov020 field_wfbc_data_local.c)
# at the tiles of a table in archive a/1/5/4, member 0x22 for Black City and
# 0x23 for White Forest: ten (x, z) byte pairs, the residents' places, before
# the items'.  A resident the player talks to can battle; White Forest's grass
# has wild Pokemon although its zone header names no encounter table.
WFBC = {0: 0x22, 424: 0x23}
# Grass whose wild battles can be double (ov021 map_attr.c
# MAP_ATTR_IsAnyDoubleGrass: field_encount.c makes 40% of them double when
# two Pokemon can fight)
DOUBLE_GRASS = {0x06, 0x07, 0x09, 0x22}
WFBC_WILD = {424}
# The script commands that start a wild battle (StartScriptedWildBattle); this and the tables below are set anew by
# games/bw2/world/battle_spots.py, which runs this tool for Black 2
WILD_BATTLE = {0x178}
SOURCE = 'tools/battle_spots.py'
# The catching lesson (script command 0x17D, SCRCMD_PROC_FLD_CallCatchTutorial: the professor's Minccino against a
# wild Patrat of level 2; the battle setup's competitor is 4): {zone: the script that starts it}.  Its row holds, as a
# legendary's, 100000 + level * 1000 + species (bmap_spots.h BMAP_SPOT_CATCH_LESSON).  Route 1's is the game's only
# one; the same word in five other script files is not a command there (Abyssal Ruins, Tubeline Bridge, N's Castle,
# Abundant Shrine, a file no zone uses).
CATCH_LESSON = {317: 1}
CATCH_LESSON_TID = 100000 + 2 * 1000 + 504
LEADER_CODES = {85, 86, 87, 88, 89, 90, 91, 162, 178, 179}
# NPC dir codes: 0 up (-z), 1 down (+z), 2 left (-x), 3 right (+x)
# Story fights placed from their scenes (docs/battle-backdrop.md, "Story
# fights"): row id -> the opponent's tile and dir, and the player's tile at
# the battle command (None: the side of the opponent nearest the way in, as
# for a character one talks to).  Read off each fight's script as the game
# runs it: the trigger, character or map load that starts it, the calls and
# jumps it takes, the objects it adds, places and walks (StartMmdlAnime,
# AddMmdl, InitMmdlGridPosition) up to StartTrainerBattle.  Without this the
# table put a fight whose script nobody stands on at the map's entrance.
SCENE_PLACES = {
    # a character one talks to, whose script is not its own row
    'T18.s33a': (13, 11, 0, None),      # Nacrene Gym quiz: School Kid (entry 5)
    'T18.s33b': (6, 3, 0, None),        # Nacrene Gym quiz: Scientist (entry 6)
    'T23.s5b': (3, 3, 0, None),         # Nacrene house: the Lass
    'T29.s21': (38, 24, 1, None),       # Castelia Gym: the Harlequin in the honey (object 7)
    'T30.s7': (15, 17, 1, None),        # Castelia: the Dancer
    'T37.s4': (17, 22, 1, None),        # Castelia: the Dancer
    # Opelucid Gym: the Veteran.  He is placed on a rail (his header's words are line 40, cell 1, not a tile): on
    # the curved ramp of the upper walkways, at (513.1, 112.0, 600.8) by the zone's rail file (a/0/7/9 member 3; an
    # arc about (440, 112, 552)).  The player comes along the line from its far end (cell 2: 518.8, 584.6).
    'T121.s11': (32, 37, 0, (32, 36)),
    'T193.s12a': (5, 7, 1, None),       # Cold Storage: the four grunts
    'T193.s12b': (4, 9, 0, None),
    'T193.s12c': (5, 8, 2, None),
    'T193.s12d': (5, 9, 0, None),
    'T237.0b': (4, 3, 1, None),         # Liberty Garden: Victini
    'T239.s5': (4, 2, 0, None),         # P2 Laboratory: the Scientist
    'T254.s12': (15, 155, 1, None),     # Tubeline Bridge: the Biker on the bridge
    'T255.s20': (77, 47, 1, None),      # Village Bridge: the Baker
    'T278.0b': (16, 39, 1, None),       # N's Castle: Reshiram / Zekrom at the stone
    'T278.s16': (16, 49, 0, None),      # N's Castle: Ghetsis
    'T321.s21a': (741, 562, 1, None),   # Route 3: the Twins
    'T335.6': (7, 4, 2, None),          # Guidance Chamber: Cobalion
    # Abundant Shrine: Landorus.  Its character waits off the map's top edge (22, 0) until the player checks the
    # shrine (model b1_00177 at 360, 184, tile 22, 11), then comes down before it: on the tile in front of the shrine.
    'T376.3': (22, 12, 1, None),
    'T396.s13': (6, 6, 3, None),        # Nuvema: Bianca in her house
    'T412.s3': (716, 307, 1, None),     # Undella: the Riches
    # scenes: someone walks up (or is placed) before the fight
    'T16.s17': (644, 583, 1, (644, 584)),       # Nacrene: N is added above and walks down
    'T31.5': (12, 33, 0, (12, 32)),             # Castelia: the grunt that steps up to you
    'T62.s21': (430, 468, 1, (430, 469)),       # Nimbasa: the grunts by the ferris wheel
    'T63.s17a': (16, 14, 1, (16, 15)),          # Nimbasa Gym: the coaster stop ambush (object 4)
    'T63.s17b': (49, 39, 1, (49, 40)),          # Nimbasa Gym: the coaster stop ambush (object 0)
    'T64.s7': (54, 15, 3, (55, 15)),            # Nimbasa: the script places you at (55, 15) facing west
    'T96.s16': (165, 405, 2, (164, 405)),       # Driftveil: Bianca walks in from the east
    'T144.s6': (16, 8, 1, (16, 9)),             # Pokemon League: Alder
    'T152.s7a': (27, 9, 1, (27, 10)),           # Dreamyard: the grunts
    'T152.s7b': (27, 9, 1, (27, 10)),
    'T155.26': (43, 30, 1, (43, 31)),           # Pinwheel Forest: you step up 2, the grunt down 1
    'T155.s15': (60, 74, 0, (60, 73)),          # Pinwheel Forest: the grunt at the south trigger
    'T167.0': (10, 7, 3, (11, 7)),              # Relic Castle: the grunt walks 4 east to you
    'T195.s8': (68, 13, 2, (67, 13)),           # Chargestone Cave: you step east and fight at once
    'T197.5': (16, 47, 1, (16, 48)),            # Chargestone Cave: two grunts close in on you
    'T197.5b': (15, 48, 3, (16, 48)),
    'T198.3': (144, 209, 0, (144, 208)),        # Twist Mountain: Cheren walks up 5
    'T212.s8a': (12, 12, 2, (11, 12)),          # Dragonspiral Tower: the grunts around you
    'T212.s8b': (11, 13, 0, (11, 12)),
    'T237.0': (4, 8, 1, (4, 9)),                # Liberty Garden: the grunt walks down 2
    'T278.0': (16, 13, 1, (16, 14)),            # N's Castle: N steps down 1, you up 1
    'T319.10': (784, 615, 0, (784, 614)),       # Route 2: Bianca runs up from the south-west
    'T321.s21b': (718, 563, 2, (717, 563)),     # Route 3: Cheren walks west to you
    'T324.0': (23, 6, 3, (24, 6)),              # Wellspring Cave: the grunts (Cheren beside you)
    'T324.0b': (23, 6, 3, (24, 6)),
    'T326.s13': (430, 584, 1, (430, 585)),      # Route 4: Cheren comes down to you
    'T329.s11a': (373, 437, 2, (372, 437)),     # Route 5: Cheren
    'T329.s11b': (358, 435, 1, (358, 437)),     # Route 5: the two kids, with Cheren beside you
    'T345.s8': (242, 180, 3, (243, 180)),       # Route 8: Bianca walks up to the trigger
    'T355.8': (476, 118, 3, (477, 118)),        # Route 10: Cheren
    'T397.28': (786, 657, 1, (786, 658)),       # Accumula: N, after the Plasma speech
}
# Rows a byte scan found but no script path reaches (the trainer's real
# fight is its sight-line row: T152.10, T155.13, T321.9).
STORY_PHANTOMS = {'T23.s5a', 'T42.0', 'T149.s9'}
DIRV = {0: (0, -1), 1: (0, 1), 2: (-1, 0), 3: (1, 0)}


def facing_deg(vx, vz):
    """The game's facing as degrees: 0 north (-z), 90 west, 180 south, 270 east."""
    return {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}[(vx, vz)]


# ---------------------------------------------------------------- ROM data

def narc(path):
    d = open(path, 'rb').read()
    off, fat, img = 16, None, None
    while off < len(d):
        mg = d[off:off + 4]
        sz = struct.unpack_from('<I', d, off + 4)[0]
        if mg == b'BTAF':
            n = struct.unpack_from('<I', d, off + 8)[0]
            fat = [struct.unpack_from('<II', d, off + 12 + 8 * i) for i in range(n)]
        if mg == b'GMIF':
            img = off + 8
        off += sz
    return [d[img + a:img + b] for a, b in fat]


def msg_bank(member):
    """One text bank of a/0/0/2, decrypted (plain text only)."""
    ne = struct.unpack_from('<H', member, 2)[0]
    bo = struct.unpack_from('<I', member, 12)[0]
    out = []
    for k in range(ne):
        o, n, _ = struct.unpack_from('<IHH', member, bo + 4 + 8 * k)
        key = (0x7C89 + 0x2983 * k) & 0xFFFF
        s = ''
        for j in range(n):
            c = struct.unpack_from('<H', member, bo + o + 2 * j)[0] ^ key
            key = ((key << 3) | (key >> 13)) & 0xFFFF
            if c == 0xFFFF:
                break
            if c in (0x246D, 0x246E):       # the male and female signs
                s += '♂' if c == 0x246D else '♀'
            elif c in (0x2486, 0x2487):     # the PK and MN glyphs
                s += 'Pokemon' if c == 0x2486 else ''
            else:
                s += chr(c) if c < 0xD800 else ''
        out.append(s)
    return out


class Rom:
    def __init__(self, root):
        a = os.path.join(root, 'a')
        self.zh = narc(os.path.join(a, '0', '1', '2'))[0]
        self.mats = narc(os.path.join(a, '0', '0', '9'))
        self.chunks = narc(os.path.join(a, '0', '0', '8'))
        self.events = narc(os.path.join(a, '1', '2', '5'))
        self.trdata = narc(os.path.join(a, '0', '9', '2'))
        self.scripts = narc(os.path.join(a, '0', '5', '7'))
        msgs = narc(os.path.join(a, '0', '0', '2'))
        self.places = msg_bank(msgs[89])
        self.classes = msg_bank(msgs[191])
        self.wfbc = narc(os.path.join(a, '1', '5', '4'))
        self.species = msg_bank(msgs[70])
        self.nzones = len(self.zh) // 48

    def zone(self, z):
        h = self.zh[z * 48:z * 48 + 48]
        return dict(matrix=struct.unpack_from('<H', h, 4)[0],
                    encount=struct.unpack_from('<H', h, 0x14)[0],
                    event=struct.unpack_from('<H', h, 0x16)[0],
                    place=struct.unpack_from('<H', h, 0x1A)[0] & 0x3FF)

    def name(self, z):
        if z in GYMS:
            return GYMS[z]
        p = self.zone(z)['place']
        return self.places[p] if p < len(self.places) and self.places[p] else 'Zone %d' % z

    def tiles(self, z):
        """{(tx, tz): (cls, terrain, encounter)} over the zone's own cells;
        cls 'open', 'water' or 'blocked' (open beats water beats blocked over
        the planes of a two-plane chunk)."""
        m = self.mats[self.zone(z)['matrix']]
        mode = struct.unpack_from('<H', m, 0)[0]
        w, h = struct.unpack_from('<HH', m, 4)
        cells = struct.unpack_from('<%dI' % (w * h), m, 8)
        zones = struct.unpack_from('<%dI' % (w * h), m, 8 + 4 * w * h) if mode == 1 else None
        if zones is not None and z not in zones:
            zones = None
        rank = {'blocked': 0, 'water': 1, 'open': 2}
        out = {}
        for ci, c in enumerate(cells):
            if c == 0xFFFFFFFF or c >= len(self.chunks):
                continue
            if zones is not None and zones[ci] != z:
                continue
            b = self.chunks[c]
            if b[:2] == b'NG':
                continue
            planes = 2 if b[:2] == b'GC' else 1
            cx, cz = ci % w, ci // w
            for pl in range(planes):
                at = struct.unpack_from('<I', b, 8 + 4 * pl)[0]
                if at + 4 + 8192 > len(b) or struct.unpack_from('<HH', b, at) != (32, 32):
                    continue
                for i in range(1024):
                    attr = struct.unpack_from('<I', b, at + 4 + 8 * i + 4)[0] & 0x7FFFFFFF
                    t, flags = attr & 0xFFFF, attr >> 16
                    k = 'water' if t in WATER else ('blocked' if flags & 1 else 'open')
                    key = (cx * 32 + i % 32, cz * 32 + i // 32)
                    old = out.get(key)
                    enc = bool(flags & 4) or (old is not None and old[2])
                    if old is None or rank[k] > rank[old[0]]:
                        out[key] = (k, t, enc)
                    else:
                        out[key] = (old[0], old[1], enc)
        return out

    def event_file(self, z):
        f = self.events[self.zone(z)['event']]
        if len(f) < 8:
            return [], []
        nbg, nnpc, ncon = f[4], f[5], f[6]
        off = 8 + nbg * 0x14
        npcs = []
        for i in range(nnpc):
            r = off + i * 0x24
            h = struct.unpack_from('<10H', f, r)
            if struct.unpack_from('<I', f, r + 0x18)[0] != 0:
                continue                    # a rail position
            gx, gz = struct.unpack_from('<HH', f, r + 0x1C)
            npcs.append(dict(obj=h[0], code=h[1], move=h[2], type=h[3], script=h[5],
                             dir=h[6], sight=h[7], gx=gx, gz=gz))
        off += nnpc * 0x24
        warps = []
        for i in range(ncon):
            r = off + i * 0x14
            pos_type = struct.unpack_from('<H', f, r + 6)[0]
            if pos_type != 0:
                continue
            # (the place is in sixteenths of a tile, the size in tiles, as
            # tools/scene_walks.py reads them: the place was taken as tiles,
            # so the walks from the doors started 16 times too far out)
            x, _y, zz, sx, sz = struct.unpack_from('<hhhHH', f, r + 8)
            warps.append((x // 16, zz // 16, max(sx, 1), max(sz, 1)))
        return npcs, warps

    def story_battles(self, z):
        """{script number: [fight, ...]} of the zone's scripts that start a
        battle, a fight being a dict (kind 'T' with tid and tn, or 'W' with
        species and level).  The commands: 0x85 StartTrainerBattle (u16
        trainer, second, third), 0x86 StartMultiTrainerBattle (ally, then
        two opponents), 0x94 StartTrainerBattleWithMon, 0x178
        StartScriptedWildBattle (species, level, flags).  The script file
        begins with u32 offsets (each from the end of its own field) ended by
        u16 0xFD13; the commands are u16 numbers with their arguments.  A byte
        scan: the arguments must be trainer ids or 0, so a stray number in the
        data is rare and costs at most a row to check by eye (trainer 30 starts a run of
        stray words in Castelia City: its 0x86 and 0x94 are skipped, its
        0x85 stays as the table had it).  Commands less than 100 bytes apart
        are the versions of one fight (the opponent depends on the player's
        starter); the ids of a fight are consecutive, first and tn of them."""
        sid = struct.unpack_from('<H', self.zh, z * 48 + 6)[0]
        if sid >= len(self.scripts):
            return {}
        f = self.scripts[sid]
        ents, o = [], 0
        while o + 4 <= len(f) and struct.unpack_from('<H', f, o)[0] != 0xFD13:
            ents.append(o + 4 + struct.unpack_from('<i', f, o)[0])
            o += 4
        ntr = len(self.trdata)
        hits = collections.defaultdict(list)        # script -> [(offset, what)]
        for o in range(0, len(f) - 9):
            cmd = struct.unpack_from('<H', f, o)[0]
            if cmd in (0x85, 0x86, 0x94):
                n = 3 if cmd == 0x85 else 4
                args = struct.unpack_from('<%dH' % n, f, o + 2)
                if not all(a == 0 or a < ntr for a in args) or args[0] == 0:
                    continue
                tids = [t for t in (args[1:3] if cmd == 0x86 else args[:1]) if t]
                if not tids or (cmd != 0x85 and args[0] in STRAY_TRAINERS):
                    continue
                what = ('T', tuple(tids))
            elif cmd in WILD_BATTLE:
                # StartScriptedWildBattle: u16 species, u16 level, u16 flags
                a, b, _c = struct.unpack_from('<HHH', f, o + 2)
                if not 1 <= a <= 649 or not 1 <= b <= 100:
                    continue
                what = ('W', a, b)
            else:
                continue
            sn = max((i + 1 for i, e in enumerate(ents) if e <= o), default=0)
            if sn:
                hits[sn].append((o, what))
        out = {}
        for sn, hs in hits.items():
            clusters, last = [], None
            for o, what in hs:
                if last is None or o - last > 100 or what[0] != clusters[-1][0][1][0]:
                    clusters.append([])
                clusters[-1].append((o, what))
                last = o
            fights, seen = [], set()
            for cl in clusters:
                if cl[0][1][0] == 'W':
                    # the versions of one fight (Reshiram or Zekrom): the first
                    w = cl[0][1]
                    if w not in seen:
                        seen.add(w)
                        fights.append(dict(kind='W', species=w[1], level=w[2]))
                    continue
                ids = sorted({t for _o, w in cl for t in w[1]})
                run = [ids[0]]
                for t in ids[1:] + [None]:
                    if t is not None and t == run[-1] + 1:
                        run.append(t)
                        continue
                    if tuple(run) not in seen:
                        seen.add(tuple(run))
                        fights.append(dict(kind='T', tid=run[0], tn=len(run)))
                    run = [t]
            out[sn] = fights
        return out

    def script_movers(self, z, sn):
        """{object id: count} of the movement commands (0x64: u16 object,
        s32 movement) in script `sn` of the zone: the characters it walks
        (a story battle's opponent walks up to the player)."""
        sid = struct.unpack_from('<H', self.zh, z * 48 + 6)[0]
        f = self.scripts[sid]
        ents, o = [], 0
        while o + 4 <= len(f) and struct.unpack_from('<H', f, o)[0] != 0xFD13:
            ents.append(o + 4 + struct.unpack_from('<i', f, o)[0])
            o += 4
        if not 1 <= sn <= len(ents):
            return {}
        start = ents[sn - 1]
        end = min([e for e in ents if e > start] + [len(f)])
        out = {}
        for o in range(start, end - 7):
            if struct.unpack_from('<H', f, o)[0] == 0x64:
                ob = struct.unpack_from('<H', f, o + 2)[0]
                out[ob] = out.get(ob, 0) + 1
        return out

    def multi_battles(self, z):
        """{first opponent: ally} of the zone's 0x86 StartMultiTrainerBattle
        commands (u16 ally, opponent, opponent, flags): the battles the player
        fights beside a character of the story (Cheren)."""
        sid = struct.unpack_from('<H', self.zh, z * 48 + 6)[0]
        if sid >= len(self.scripts):
            return {}
        f = self.scripts[sid]
        ntr = len(self.trdata)
        out = {}
        for o in range(0, len(f) - 9):
            if struct.unpack_from('<H', f, o)[0] != 0x86:
                continue
            args = struct.unpack_from('<4H', f, o + 2)
            if args[0] == 0 or args[0] in STRAY_TRAINERS or not all(a == 0 or a < ntr for a in args):
                continue
            opp = [t for t in args[1:3] if t]
            if opp:
                out.setdefault(opp[0], args[0])
        return out

    def trainer_battle(self, tid):
        """The trainer's battle: 0 single, 1 double, 2 triple, 3 rotation."""
        if 0 <= tid < len(self.trdata) and len(self.trdata[tid]) > 2:
            return self.trdata[tid][2]
        return 0

    def trainer_class(self, tid):
        if 0 <= tid < len(self.trdata) and len(self.trdata[tid]) > 1:
            c = self.trdata[tid][1]
            if c < len(self.classes):
                return self.classes[c]
        return 'Trainer'


# ---------------------------------------------------------------- analysis

def walk_cost(cell):
    if cell is None or cell[0] == 'blocked':
        return None
    return 1 if cell[0] == 'open' else 4         # water: surfing, later in the game


def reach(tiles, warps):
    """Distance from the zone's entrances over the walk grid, and the step
    each tile was reached by (dx, dz)."""
    dist, step = {}, {}
    heap = []
    import heapq
    starts = set()
    for x, z, sx, sz in warps:
        for a in range(sx):
            for b in range(sz):
                starts.add((x + a, z + b))
    for (x, z), c in tiles.items():
        if walk_cost(c) is None:
            continue
        for dx, dz in DIRV.values():
            if (x + dx, z + dz) not in tiles:
                starts.add((x, z))
                break
    for s in starts:
        if walk_cost(tiles.get(s)) is not None or s in tiles:
            dist[s] = 0
            step[s] = None
            heapq.heappush(heap, (0, s))
    while heap:
        d, (x, z) = heapq.heappop(heap)
        if d > dist.get((x, z), 1 << 30):
            continue
        for dx, dz in DIRV.values():
            n = (x + dx, z + dz)
            c = walk_cost(tiles.get(n))
            if c is None:
                continue
            if d + c < dist.get(n, 1 << 30):
                dist[n] = d + c
                step[n] = (dx, dz)
                heapq.heappush(heap, (d + c, n))
    return dist, step


def patches(tiles):
    """The zone's encounter tiles in patches: tiles two or fewer apart join
    one patch; land and water apart."""
    enc = {k for k, c in tiles.items() if c[2] and c[0] != 'blocked'}
    seen, out = set(), []
    for t in sorted(enc):
        if t in seen:
            continue
        water = tiles[t][0] == 'water'
        comp, q = [], collections.deque([t])
        seen.add(t)
        while q:
            x, z = q.popleft()
            comp.append((x, z))
            for a in range(-2, 3):
                for b in range(-2, 3):
                    n = (x + a, z + b)
                    if n in enc and n not in seen and (tiles[n][0] == 'water') == water:
                        seen.add(n)
                        q.append(n)
        out.append((water, comp))
    return out


def tile_center(t):
    return t[0] * 16 + 8, t[1] * 16 + 8


def analyse(rom):
    rows = []
    for z in range(rom.nzones):
        info = rom.zone(z)
        if info['matrix'] >= len(rom.mats):
            continue
        npcs, warps = rom.event_file(z)
        # a trainer: one that sees the player (type 1), a gym leader, or any
        # character whose own script is a trainer's (3000 + the trainer id:
        # Pinwheel Forest's Rangers and 35 more have other types)
        trainers = [n for n in npcs if n['type'] == 1 or (z in GYMS and n['code'] in LEADER_CODES)
                    or 3000 <= n['script'] < 4000]
        # those come after the others, so the others keep their numbers
        trainers.sort(key=lambda n: n['type'] != 1 and not (z in GYMS and n['code'] in LEADER_CODES))
        story = rom.story_battles(z)
        own = {(n['gx'], n['gz']) for n in trainers}
        storied = [n for n in npcs if n['type'] != 1 and n['script'] in story and (n['gx'], n['gz']) not in own]
        # a battle in another script: the character that script walks up,
        # else the room's only character (an Elite Four room)
        byobj = {n['obj']: n for n in npcs}
        mine = {n['script'] for n in npcs}
        for sn in story:
            if sn in mine:
                continue
            mv = {ob: c for ob, c in rom.script_movers(z, sn).items() if ob in byobj}
            pick = max(mv, key=mv.get) if mv else (npcs[0]['obj'] if len(npcs) == 1 else None)
            if pick is not None:
                n = dict(byobj[pick])
                if (n['gx'], n['gz']) not in own and all(m['obj'] != n['obj'] for m in storied):
                    n['script'] = sn
                    n['walked'] = bool(mv)
                    storied.append(n)
        has_enc = info['encount'] != 0xFFFF or z in WFBC_WILD
        if not trainers and not has_enc and not storied and not rom.story_battles(z) and z not in WFBC:
            continue
        tiles = rom.tiles(z)
        if not tiles:
            continue
        dist, step = reach(tiles, warps)
        name = rom.name(z)
        seen_tiles = set()
        nt = 0
        for n in trainers:
            if (n['gx'], n['gz']) in seen_tiles:
                continue                    # the Striaton triplets share one tile
            seen_tiles.add((n['gx'], n['gz']))
            vx, vz = DIRV.get(n['dir'], (0, 1))
            leader = n['type'] != 1 and z in GYMS and n['code'] in LEADER_CODES
            rng = 0 if leader else n['sight']
            line = [(n['gx'] + vx * k, n['gz'] + vz * k) for k in range(1, max(rng, 1) + 1)]
            line = [t for t in line if walk_cost(tiles.get(t)) is not None] or [(n['gx'] + vx, n['gz'] + vz)]
            best = min(line, key=lambda t: dist.get(t, 1 << 30))
            nt += 0 if leader else 1
            if leader:
                label = '%s: leader' % name
            else:
                label = '%s: %s (trainer %d)' % (name, rom.trainer_class(n['script'] - 3000), nt)
            px, pz = tile_center(best)
            rows.append(dict(id='T%d.%d' % (z, n['obj']), kind='T', zone=z, label=label,
                             tid=n['script'] - 3000 if n['script'] >= 3000 else '-',
                             tx=n['gx'], tz=n['gz'], dir=n['dir'], range=rng,
                             px=px, pz=pz, pf=facing_deg(-vx, -vz), mode='auto'))
        if z in WFBC:
            pos = rom.wfbc[WFBC[z]]
            for k in range(10):
                tx, tz = pos[2 * k], pos[2 * k + 1]
                near = [(tx + dx, tz + dz) for dx, dz in (DIRV[1], DIRV[0], DIRV[2], DIRV[3])]
                near = [t for t in near if walk_cost(tiles.get(t)) is not None] or [(tx, tz + 1)]
                best = min(near, key=lambda t: dist.get(t, 1 << 30))
                fx, fz = tx - best[0], tz - best[1]
                px, pz = tile_center(best)
                rows.append(dict(id='T%d.r%d' % (z, k + 1), kind='T', zone=z,
                                 label='%s: resident %d' % (name, k + 1), tid='-',
                                 tx=tx, tz=tz, dir=1, range=0,
                                 px=px, pz=pz, pf=facing_deg(fx, fz), mode='auto'))
        # a gym leader's battle is the leader row's (the leader's own talk
        # script jumps to it): its trainers go there, no second row.  The
        # leaders of one gym (the starter picks one) are one range.
        if z in GYMS:
            lead = [w for fl in story.values() for w in fl
                    if w['kind'] == 'T' and rom.trainer_class(w['tid']) == 'Leader']
            if lead:
                lo = min(w['tid'] for w in lead)
                hi = max(w['tid'] + w['tn'] - 1 for w in lead)
                tid, tn = (lo, hi - lo + 1) if hi - lo < 4 else (lead[0]['tid'], lead[0]['tn'])
                for r in rows:
                    if r['zone'] == z and r['label'].endswith(': leader') and r.get('tid', '-') == '-':
                        r['tid'], r['tn'] = tid, tn
            for sn in list(story):
                if any(w in lead for w in story[sn]):
                    del story[sn]           # a leader's script: its other fights are the gym's
            storied = [n for n in storied if story.get(n['script'])]
        # a character that starts off the walkable map (a script hides it
        # there and walks it in: Tubeline Bridge's bikers) has no place yet
        storied = [n for n in storied if not n.get('walked') or walk_cost(tiles.get((n['gx'], n['gz']))) is not None
                   or any(walk_cost(tiles.get((n['gx'] + dx, n['gz'] + dz))) is not None for dx, dz in DIRV.values())]
        # the trainers that already have a row (the gym trainers of a
        # leader's script are the sight-line ones)
        covered = {int(r['tid']) + k for r in rows if str(r.get('tid', '-')).isdigit()
                   for k in range(int(r.get('tn', 1)) if str(r.get('tn', 1)).isdigit() else 1)}
        for n in storied:
            # a story battle: the character stands where its header puts it
            # (the script may walk it up first), the player faces it
            vx, vz = DIRV.get(n['dir'], (0, 1))
            near = [(n['gx'] + vx, n['gz'] + vz)] + [(n['gx'] + dx, n['gz'] + dz) for dx, dz in DIRV.values()]
            near = [t for t in near if walk_cost(tiles.get(t)) is not None] or [(n['gx'] + vx, n['gz'] + vz)]
            best = min(near, key=lambda t: dist.get(t, 1 << 30))
            px, pz = tile_center(best)
            fx, fz = n['gx'] - best[0], n['gz'] - best[1]
            pf = facing_deg(fx, fz) if (fx, fz) in DIRV.values() else facing_deg(-vx, -vz)
            fights = [w for w in story[n['script']]
                      if w['kind'] == 'W' or not any(w['tid'] + k in covered for k in range(w['tn']))]
            for k, what in enumerate(fights):
                # the first fight of the character's script keeps the plain id;
                # the next ones get b, c and so on
                rid = 'T%d.%d%s' % (z, n['obj'], 'bcdefgh'[k - 1] if k else '')
                tn = 1
                if what['kind'] == 'T':
                    label, tid, tn = '%s: %s (story)' % (name, rom.trainer_class(what['tid'])), what['tid'], what['tn']
                else:
                    # a legendary (or another one-off Pokemon): the trainer column
                    # holds 100000 + level * 1000 + species (the editor's preview
                    # starts a wild battle with it)
                    sp = rom.species[what['species']] if what['species'] < len(rom.species) else '#%d' % what['species']
                    label, tid = '%s: %s (legendary)' % (name, sp), 100000 + what['level'] * 1000 + what['species']
                rows.append(dict(id=rid, kind='T', zone=z,
                                 label=label, tid=tid, tn=tn,
                                 tx=n['gx'], tz=n['gz'], dir=n['dir'], range=0,
                                 px=px, pz=pz, pf=pf, mode='auto'))
        # every other fight a script of the zone starts (a guard by a door, a
        # scene's grunt, an Elite Four rematch, a gym trainer the leader's
        # script calls): a row of its own, at the character that runs the
        # script, else where the player comes in.  Fights of one script with
        # the same trainer class and consecutive ids are the versions of one
        # fight (the starter picks one): they share the row.
        covered = {int(r['tid']) + k for r in rows if str(r.get('tid', '-')).isdigit()
                   for k in range(int(r.get('tn', 1)) if str(r.get('tn', 1)).isdigit() else 1)}
        entry = min(dist, key=lambda t: (dist[t], t)) if dist else None
        if entry is None:
            # no way in found (the walk found no entrance): the walkable tile
            # nearest the middle of the zone's walkable ground
            walk = [t for t in tiles if walk_cost(tiles.get(t)) is not None]
            if walk:
                mx = sum(t[0] for t in walk) / len(walk)
                mz = sum(t[1] for t in walk) / len(walk)
                entry = min(walk, key=lambda t: ((t[0] - mx) ** 2 + (t[1] - mz) ** 2, t))
        nx = 0
        for sn, fl in sorted(rom.story_battles(z).items()):
            fights = sorted((w for w in fl if w['kind'] == 'T' and
                             not any(w['tid'] + k in covered for k in range(w['tn']))), key=lambda w: w['tid'])
            merged = []
            for w in fights:
                last = merged[-1] if merged else None
                if (last is not None and w['tid'] == last['tid'] + last['tn'] and
                        rom.trainer_class(w['tid']) == rom.trainer_class(last['tid'])):
                    last['tn'] += w['tn']
                else:
                    merged.append(dict(w))
            # a one-off Pokemon a trigger or the map's load starts (Dragonspiral Tower's Reshiram or Zekrom after the
            # game, Dreamyard's Musharna, Lostlorn Forest's Zoroark): a row of its own, unless a character's own
            # script already has that fight in this zone
            had = {int(r['tid']) for r in rows if r['zone'] == z and str(r.get('tid', '-')).isdigit()}
            for w in fl:
                tidw = 100000 + w['level'] * 1000 + w['species'] if w['kind'] == 'W' else None
                if tidw is not None and tidw not in had:
                    merged.append(dict(w, tid=tidw, tn=1))
                    had.add(tidw)
            runner = next((n for n in npcs if n['script'] == sn), None)
            for w in merged:
                if runner is not None:
                    vx, vz = DIRV.get(runner['dir'], (0, 1))
                    near = [(runner['gx'] + vx, runner['gz'] + vz)] + \
                           [(runner['gx'] + dx, runner['gz'] + dz) for dx, dz in DIRV.values()]
                    near = [t for t in near if walk_cost(tiles.get(t)) is not None] or \
                           [(runner['gx'] + vx, runner['gz'] + vz)]
                    best = min(near, key=lambda t: dist.get(t, 1 << 30))
                    fx, fz = runner['gx'] - best[0], runner['gz'] - best[1]
                    pf = facing_deg(fx, fz) if (fx, fz) in DIRV.values() else facing_deg(-vx, -vz)
                    tx, tz, d, rid = runner['gx'], runner['gz'], runner['dir'], 'T%d.s%d' % (z, sn)
                elif entry is not None:
                    best, pf = entry, 0
                    s0 = step.get(entry)
                    pf = facing_deg(*s0) if s0 else 0
                    tx, tz, d, rid = entry[0], entry[1], 1, 'T%d.s%d' % (z, sn)
                else:
                    continue
                nx += 1
                rid += '' if len(merged) == 1 else 'abcdefgh'[merged.index(w)]
                px, pz = tile_center(best)
                if w['kind'] == 'W':
                    sp = rom.species[w['species']] if w['species'] < len(rom.species) else '#%d' % w['species']
                    label = '%s: %s (legendary)' % (name, sp)
                else:
                    label = '%s: %s (story)' % (name, rom.trainer_class(w['tid']))
                rows.append(dict(id=rid, kind='T', zone=z, label=label,
                                 tid=w['tid'], tn=w['tn'], tx=tx, tz=tz, dir=d, range=0,
                                 px=px, pz=pz, pf=pf, mode='auto'))
                if w['kind'] == 'T':
                    covered.update(range(w['tid'], w['tid'] + w['tn']))
        if z in CATCH_LESSON:
            # the catching lesson: before the character whose script starts it, as a story battle's
            runner = next((n for n in npcs if n['script'] == CATCH_LESSON[z]), None)
            if runner is not None:
                vx, vz = DIRV.get(runner['dir'], (0, 1))
                near = [(runner['gx'] + vx, runner['gz'] + vz)] + \
                       [(runner['gx'] + dx, runner['gz'] + dz) for dx, dz in DIRV.values()]
                near = [t for t in near if walk_cost(tiles.get(t)) is not None] or \
                       [(runner['gx'] + vx, runner['gz'] + vz)]
                best = min(near, key=lambda t: dist.get(t, 1 << 30))
                fx, fz = runner['gx'] - best[0], runner['gz'] - best[1]
                pf = facing_deg(fx, fz) if (fx, fz) in DIRV.values() else facing_deg(-vx, -vz)
                px, pz = tile_center(best)
                rows.append(dict(id='T%d.s%d' % (z, CATCH_LESSON[z]), kind='T', zone=z,
                                 label='%s: Catching lesson (story)' % name, tid=CATCH_LESSON_TID, tn=1,
                                 tx=runner['gx'], tz=runner['gz'], dir=runner['dir'], range=0,
                                 px=px, pz=pz, pf=pf, mode='auto'))
        if has_enc:
            np = 0
            for water, comp in sorted(patches(tiles), key=lambda p: (min(p[1])[1], min(p[1])[0])):
                if len(comp) < 2:
                    continue                # a lone tile (a hidden grass tuft)
                np += 1
                xs = [t[0] for t in comp]
                zs = [t[1] for t in comp]
                first = min(comp, key=lambda t: (dist.get(t, 1 << 30), t))
                s = step.get(first)
                pf = facing_deg(*s) if s else 0
                px, pz = tile_center(first)
                dbl = not water and any(tiles[t][1] in DOUBLE_GRASS for t in comp)
                rows.append(dict(id='A%d.%d' % (z, np), kind='A', zone=z,
                                 label='%s: %s %d' % (name, 'water' if water else 'area', np),
                                 rx0=min(xs), rz0=min(zs), rx1=max(xs), rz1=max(zs),
                                 px=px, pz=pz, pf=pf, mode='auto', db=int(dbl)))
            if np == 0 and z in WFBC_WILD:
                # White Forest's grass comes with the blocks the game builds
                # around the residents, not in the map's own tiles: one area
                # over the walkable ground
                walk = [t for t in tiles if walk_cost(tiles.get(t)) is not None]
                if walk:
                    xs = [t[0] for t in walk]
                    zs = [t[1] for t in walk]
                    mx, mz = (min(xs) + max(xs)) / 2, (min(zs) + max(zs)) / 2
                    mid = min(walk, key=lambda t: ((t[0] - mx) ** 2 + (t[1] - mz) ** 2, t))
                    px, pz = tile_center(mid)
                    rows.append(dict(id='A%d.1' % z, kind='A', zone=z, label='%s: area 1' % name,
                                     rx0=min(xs), rz0=min(zs), rx1=max(xs), rz1=max(zs),
                                     px=px, pz=pz, pf=0, mode='auto'))
    rows = apply_scenes(rom, rows)
    mark_doubles(rom, rows)
    return rows


def apply_scenes(rom, rows):
    """SCENE_PLACES over the rows, STORY_PHANTOMS left out."""
    out = []
    reached = {}
    for r in rows:
        if r['id'] in STORY_PHANTOMS:
            continue
        sc = SCENE_PLACES.get(r['id'])
        if sc is not None:
            z = r['zone']
            tx, tz, d, me = sc
            if me is None:
                if z not in reached:
                    tiles = rom.tiles(z)
                    _npcs, warps = rom.event_file(z)
                    reached[z] = (tiles, reach(tiles, warps)[0])
                tiles, dist = reached[z]
                vx, vz = DIRV[d]
                near = [(tx + vx, tz + vz)] + [(tx + dx, tz + dz) for dx, dz in DIRV.values()]
                near = [t for t in near if walk_cost(tiles.get(t)) is not None] or [(tx + vx, tz + vz)]
                me = min(near, key=lambda t: dist.get(t, 1 << 30))
            fx, fz = tx - me[0], tz - me[1]
            px, pz = tile_center(me)
            r = dict(r, tx=tx, tz=tz, dir=d, px=px, pz=pz,
                     pf=facing_deg(fx, fz) if (fx, fz) in DIRV.values() else facing_deg(-DIRV[d][0], -DIRV[d][1]))
        out.append(r)
    missing = set(SCENE_PLACES) - {r['id'] for r in out}
    if missing:
        raise SystemExit('SCENE_PLACES names rows the table does not have: %s' % ', '.join(sorted(missing)))
    return out


def sight_line(tiles, r):
    """The tiles a trainer row's sight covers, up to the first blocked one."""
    vx, vz = DIRV.get(int(r['dir']), (0, 1))
    out = []
    for k in range(1, int(r['range']) + 1):
        t = (int(r['tx']) + vx * k, int(r['tz']) + vz * k)
        if walk_cost(tiles.get(t)) is None:
            break
        out.append(t)
    return out


def mark_doubles(rom, rows):
    """The column db of the trainer rows: 1 when the trainer's own battle is
    a double one (a/0/9/2 byte 2), or when its sight line crosses another
    trainer's, where the two see the player at once and fight together (a
    tag battle).  The wild areas have theirs from their grass."""
    byzone = collections.defaultdict(list)
    for r in rows:
        if r['kind'] == 'T':
            byzone[r['zone']].append(r)
    for z, trs in byzone.items():
        # a battle beside an ally (the column al: the ally's trainer number,
        # the first of the versions by the player's starter)
        multi = rom.multi_battles(z)
        for r in trs:
            tid = r.get('tid', '-')
            if isinstance(tid, int):
                ally = next((a for o, a in multi.items() if tid <= o < tid + int(r.get('tn', 1))), None)
                if ally is not None:
                    r['al'] = ally
        tiles = None
        lines = {}
        for r in trs:
            if int(r['range']) > 0:
                if tiles is None:
                    tiles = rom.tiles(z)
                lines[r['id']] = set(sight_line(tiles, r))
        for r in trs:
            tid = r.get('tid', '-')
            own = isinstance(tid, int) and tid < 100000 and rom.trainer_battle(tid) == 1
            mine = lines.get(r['id'], set())
            tag = any(mine & other for i, other in lines.items() if i != r['id'])
            r['db'] = int(own or tag or r.get('al', '-') != '-')


# ---------------------------------------------------------------- the table

# A row can have several views (the column vw: 0 or missing for the first,
# 1 and on for the others, written as rows of the same id after it).  The
# table keys a first view by its id and another view by 'id#N'.

def row_key(r):
    v = r.get('vw', '-')
    return r['id'] if v in ('-', '', '0') else '%s#%s' % (r['id'], v)


def read_table(path):
    rows = collections.OrderedDict()
    if not os.path.exists(path):
        return rows
    for line in open(path, encoding='utf-8'):
        line = line.rstrip('\n')
        if not line or line.startswith('#'):
            continue
        f = line.split('\t')
        f += ['-'] * (len(COLUMNS) - len(f))
        r = dict(zip(COLUMNS, f))
        rows[row_key(r)] = r
    return rows


def fields(r):
    """A row's fields; the columns added after the first 33 are left out while
    they hold nothing, so a table from before them stays as it was."""
    f = [str(r.get(c, '-')) for c in COLUMNS]
    while len(f) > 33 and f[-1] == '-':
        f.pop()
    return f


def grouped(rows):
    """The rows with each id's other views after its first one."""
    views = collections.defaultdict(list)
    for k, r in rows.items():
        if k != r['id']:
            views[r['id']].append(r)
    for k, r in rows.items():
        if k == r['id']:
            yield r
            for v in sorted(views.get(k, []), key=lambda x: int(x['vw'])):
                yield v


def write_table(path, rows):
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# battle spots: %s, engine/world/bmap_spots.c\n' % SOURCE)
        f.write('#' + '\t'.join(COLUMNS) + '\n')
        for r in grouped(rows):
            f.write('\t'.join(fields(r)) + '\n')


def write_inc(rows):
    with open(INC, 'w', encoding='utf-8', newline='\n') as f:
        f.write('/* Generated by %s from battle_spots.tsv; do not edit. */\n' % SOURCE)
        for r in grouped(rows):
            line = '\t'.join(fields(r))
            f.write('"%s\\n"\n' % line.replace('\\', '\\\\').replace('"', '\\"'))


def c_float(q):
    t = repr(round(float(q), 2))
    return t + 'f'


def cmd_views():
    """battle_views.tsv (the measured views, docs/battle-backdrop.md) as the C table bmap_views.c includes."""
    ids = {r['id'] for r in read_table(TABLE).values()}
    n = 0
    with open(VIEWS, encoding='utf-8') as f, open(VIEWS_INC, 'w', encoding='utf-8', newline='\n') as out:
        out.write('/* Generated by tools/battle_spots.py from battle_views.tsv; do not edit. */\n')
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            v = line.rstrip('\n').split('\t')
            if len(v) != 10 or v[0] not in ids:
                raise SystemExit('battle_views.tsv: ' + line)
            out.write('{ "%s", %s },\n' % (v[0], ', '.join([c_float(q) for q in v[1:9]] + [v[9]])))
            n += 1
    print('%d measured views' % n)
    n = 0
    with open(USE, encoding='utf-8') as f, open(USE_INC, 'w', encoding='utf-8', newline='\n') as out:
        out.write('/* Generated by tools/battle_spots.py from battle_views_use.tsv; do not edit. */\n')
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            row, x, z, facings = line.split()
            if len(row) > 15 or facings.strip('0123456789abcdef'):
                raise SystemExit('battle_views_use.tsv: ' + line)
            out.write('{ "%s", %d, %d, "%s" },\n' % (row, int(x), int(z), facings))
            n += len(facings) - facings.count('0')
    print('%d tiles take one in some facing' % n)


def cmd_gen(args):
    rom = Rom(args.data)
    old = read_table(TABLE)
    rows = collections.OrderedDict()
    for r in analyse(rom):
        full = {c: '-' for c in COLUMNS}
        full.update({k: str(v) for k, v in r.items()})
        full['ok'] = '0'
        if r['id'] in old:
            for c in PLACEMENT:
                full[c] = old[r['id']][c]
        rows[r['id']] = full
    # A battle's other views (the spot editor's extra placements, keyed id#vw)
    # stay, on the battle's new data with their own placement and trainer.
    # Without this, gen kept one row a battle and dropped 364 placed views.
    for k, r in old.items():
        if k != r['id'] and r['id'] in rows:
            v = dict(rows[r['id']])
            for c in PLACEMENT + ['vw', 'tid', 'tn']:
                v[c] = r.get(c, '-')
            rows[k] = v
    write_table(TABLE, rows)
    write_inc(rows)
    kinds = collections.Counter(r['kind'] for r in rows.values())
    print('%d rows: %d trainers, %d areas' % (len(rows), kinds['T'], kinds['A']))


# The editor's first line before the defaults (engine/world/bmap_spots.c):
# every field written out, 0 where nothing was set.
OLD_USER_HEAD = '# battle spots written by the spot editor: tools/battle_spots.py merge'
# before the intro zoom default: 1 written out where it was not set
ZOOM1_USER_HEAD = '# battle spots written by the spot editor (- takes the default): tools/battle_spots.py merge'
# format 3: a trainer row's default foe distance was 9 (fd -8); it is 13 from format 4 on (bmap_spots.h)
F3_USER_HEAD = '# battle spots written by the spot editor, format 3 (- takes the default): tools/battle_spots.py merge'
FD_TRAINER_F3 = '-8'
# The fields with a default (bmap_spot_defaults): '-' takes it.
DEFAULTED = ('fd', 'is', 'it', 'tuy')


def cmd_merge(args):
    rows = read_table(TABLE)
    theirs = read_table(args.file)
    with open(args.file, encoding='utf-8') as f:
        head = f.readline().rstrip('\n')
    zeros = head == OLD_USER_HEAD
    if head in (OLD_USER_HEAD, ZOOM1_USER_HEAD):
        # a place nobody placed or checked takes the intro zoom default
        for r in theirs.values():
            if r['mode'] == 'auto' and r['ok'] in ('0', '-') and r['iz'] in ('1', '1.0'):
                r['iz'] = '-'
    if zeros:
        # a row nobody placed or checked takes the defaults where it says 0
        for r in theirs.values():
            if r['mode'] == 'auto' and r['ok'] in ('0', '-'):
                for c in DEFAULTED:
                    if r[c] in ('0', '0.0'):
                        r[c] = '-'
    if head in (OLD_USER_HEAD, ZOOM1_USER_HEAD, F3_USER_HEAD):
        # a trainer row placed by hand or checked while the default foe distance was 9 keeps it
        for r in theirs.values():
            if r['kind'] == 'T' and r['fd'] == '-' and (r['mode'] != 'auto' or r['ok'] == '1'):
                r['fd'] = FD_TRAINER_F3
    n = 0
    ids = {r['id'] for r in theirs.values()}
    for k in [k for k, r in rows.items() if r['id'] in ids and k not in theirs]:
        del rows[k]                         # a view the editor deleted
    for k, r in theirs.items():
        if k in rows and k == r['id']:
            for c in PLACEMENT:
                rows[k][c] = r[c]
            n += 1
        else:
            base = rows.get(r['id'])
            if base is not None:
                r['db'] = base.get('db', '-')   # the battle's kind is the data's
                r['al'] = base.get('al', '-')
            rows[k] = r                     # a row or a view the editor added
            n += 1
    write_table(TABLE, rows)
    write_inc(rows)
    print('merged %d rows' % n)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest='cmd', required=True)
    g = sp.add_parser('gen')
    g.add_argument('--data', required=True)
    m = sp.add_parser('merge')
    m.add_argument('file')
    sp.add_parser('inc')
    sp.add_parser('views')
    args = ap.parse_args()
    if args.cmd == 'gen':
        cmd_gen(args)
    elif args.cmd == 'merge':
        cmd_merge(args)
    elif args.cmd == 'views':
        cmd_views()
    else:
        write_inc(read_table(TABLE))


if __name__ == '__main__':
    main()
