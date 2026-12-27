#!/usr/bin/env python3
"""
tools/scene_walks.py -- the story scenes, for the scene editor
(tools/scene-editor).

The DS shows 4:3.  A wide screen shows more to the left and the right, so it
shows a character that walks off the DS screen and is removed, one placed just
off it that walks in, and one moved from one place to another.

This tool plays every scene on paper, from each tile that starts it: the
characters, the player, the fades to black.  What a script cannot know here (a
story flag, an answer) goes both ways, and each way that looks different is a
version of the scene.  What a wide screen shows and the DS does not is marked;
the mark is a hint: places on rails (Castelia's streets, the bridges) are not
worked out, and a scene another file's script starts is not
found.

  gen --data DIR [--out FILE]    write scenes.tsv (DIR holds a/0/1/2 and the rest)
  check --data DIR [--table FILE]
                                 decode every script and say what does not decode; then follow every way of the table
                                 and say which one runs into somebody, an object, a blocked tile or water

scenes.tsv is made from the player's own game data and is not kept in the
repository.
"""

import argparse
import copy
import json
import math
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import battle_spots as B  # noqa: E402

VIEWS = [('DS', 4 / 3), ('16:10', 1.6), ('16:9', 16 / 9), ('20:9', 20 / 9),
         ('21:9', 64 / 27), ('32:9', 32 / 9)]
SIZE = {'v': 2, 'p': 2, 'h': 2, 'w': 4, 'b': 1}
FORM = {'v': '<H', 'p': '<H', 'h': '<H', 'w': '<i', 'b': '<B'}
PLAYER = 255

NAME, ARGS, MOVE = {}, {}, {}
for _l in open(os.path.join(HERE, 'scene_cmds.tsv'), encoding='utf-8'):
    _f = _l.rstrip('\n').split('\t')
    if _f[0] == 'c':
        NAME[int(_f[1])] = _f[2]
        ARGS[int(_f[1])] = _f[3]
    elif _f[0] == 'm':
        MOVE[int(_f[1])] = _f[2]
NUM = {n: k for k, n in NAME.items()}


def cmd(*names):
    return {NUM[n] for n in names}


END = cmd('SCRIPT_WORK_CmdHalt', 'SCRIPT_WORK_CmdReturn', 'SCRIPT_WORK_CmdEnd', 'SCRIPT_WORK_CmdChangeScript')
JUMP = NUM['SCRIPT_WORK_CmdJump']
CALL = NUM['SCRIPT_WORK_CmdCall']
BRANCH = cmd('SCRIPT_WORK_CmdIfJump', 'SCRIPT_WORK_CmdIfCall')
WAIT = NUM['SCRIPT_WORK_CmdTimeWait']
ANIME = NUM['SCRCMD_FLDMMDL_StartMmdlAnime']
ANIME_WAIT = NUM['SCRCMD_FLDMMDL_WaitAnimeTasks']
ADD = NUM['SCRCMD_FLDMMDL_AddMmdl']
ADD_OWN = NUM['SCRCMD_FLDMMDL_AddPartyFollowerMmdl']
DELETE = NUM['SCRCMD_FLDMMDL_DeleteMmdl']
PLACE = NUM['SCRCMD_FLDMMDL_InitMmdlGridPosition']
BRIGHT = NUM['SCRCMD_SCREENEFFECTS_StartBrightnessChange']
_FX = 'SCRCMD_SCREENEFFECTS_'
DARK = cmd(*[_FX + n for n in ('FadeOutSlow', 'FadeOutSlowAltScreens', 'FadeOutFast', 'FadeOutFastAltScreens')])
LIGHT = cmd(*[_FX + n for n in ('FadeInSlowAgain', 'FadeInSlowAltScreens', 'FadeInSlow', 'StartFieldFadeIn',
                                'FadeInFast', 'FadeInFastAltScreens')]) \
    | cmd('SCRCMD_FadeInField', 'SCRCMD_PROC_FLD_StartFieldMapFadeIn')


# ---------------------------------------------------------------- the scripts

def entries(f):
    """The scripts of a script file: s32 offsets, each from the end of its own
    field, ended by 0xFD13 (a file without it holds a zone's scene table)."""
    out, o = [], 0
    while o + 4 <= len(f) and struct.unpack_from('<H', f, o)[0] != 0xFD13:
        out.append(o + 4 + struct.unpack_from('<i', f, o)[0])
        o += 4
    if o + 2 > len(f) or struct.unpack_from('<H', f, o)[0] != 0xFD13:
        return []
    return out


def decode(f, start):
    """{offset: (command, arguments, next offset)} reachable from start, and
    what did not decode."""
    ins, todo, bad = {}, [start], []
    while todo:
        o = todo.pop()
        while o not in ins:
            if o < 0 or o + 2 > len(f):
                bad.append((o, 'outside the file'))
                break
            c = struct.unpack_from('<H', f, o)[0]
            if NAME.get(c, '-') == '-':
                bad.append((o, 'command %#x' % c))
                break
            q, a = o + 2, []
            try:
                for t in ARGS[c]:
                    a.append(struct.unpack_from(FORM[t], f, q)[0])
                    q += SIZE[t]
            except struct.error:
                bad.append((o, 'cut short'))
                break
            ins[o] = (c, a, q)
            if c in (CALL, JUMP) or c in BRANCH:
                todo.append(q + a[-1])
            if c in END or c == JUMP:
                break
            o = q
    return ins, bad


def moves(f, o):
    """A movement list: (code, count) pairs ended by 0xFE; None when it is not one."""
    r = []
    while o + 4 <= len(f):
        c, n = struct.unpack_from('<HH', f, o)
        if c == 0xFE:
            return r
        if c not in MOVE:
            return None
        r.append((c, n))
        o += 4
    return None


STEP = {'Up': (0, -1), 'Down': (0, 1), 'Left': (-1, 0), 'Right': (1, 0)}


def delta(code):
    """(tiles x, tiles z, frames) of one movement command."""
    n = MOVE[code]
    m = re.match(r'(?:Walk|Dash|DashStep|Step|Hop)(Up|Down|Left|Right)(?:Face\w+?)?(\d+)F', n)
    if m:
        return STEP[m[1]] + (int(m[2]),)
    m = re.match(r'Jump(Up|Down|Left|Right)(\d)G(\d+)F', n)
    if m:
        d, g = STEP[m[1]], int(m[2])
        return d[0] * g, d[1] * g, int(m[3])
    m = re.match(r'(?:Wait|StayWalk|StayJump|Stay\w*?)(?:Up|Down|Left|Right)?(\d+)F', n)
    return (0, 0, int(m[1])) if m else (0, 0, 0)


# ---------------------------------------------------------------- the places

FACE = {'Up': 0, 'Down': 1, 'Left': 2, 'Right': 3}


def pose(code):
    """(facing or -1 to keep it, how the picture moves) of a movement command:
    w walking, d dashing, j jumping, m a mark over the head, - standing."""
    n = MOVE[code]
    m = re.search(r'Face(Up|Down|Left|Right)', n) or re.search(r'(Up|Down|Left|Right)', n)
    face = FACE[m[1]] if m and not n.startswith(('Fly', 'Anime')) else -1
    if n.startswith('Mark'):
        return -1, 'm'
    if 'Jump' in n or n.startswith(('Hop', 'Bounce')):
        return face, 'j'
    if n.startswith('Dash'):
        return face, 'd'
    if n.startswith(('Walk', 'Step', 'StayWalk')):
        return face, 'w'
    return face, '-'


class Game:
    def __init__(self, data):
        self.rom = B.Rom(data)
        self.cams = B.narc(os.path.join(data, 'a', '0', '6', '0'))[0]
        self.ground_of = {}
        # the recorded flights: frame by frame (x, y, z, facing), map units from the player
        self.flights = []
        for f in B.narc(os.path.join(data, 'a', '2', '0', '3')):
            rows = [struct.unpack_from('<9f', f, 8 + 36 * k) for k in range(struct.unpack_from('<I', f)[0])]
            self.flights.append([r[6:] + ({0: 1, 90: 3, 180: 0, 270: 2}.get(r[4], -1),) for r in rows])
        Run.flights = self.flights

    def script_file(self, z):
        return struct.unpack_from('<H', self.rom.zh, z * 48 + 6)[0]

    def events(self, z):
        """The zone's characters, its trigger areas, its doors and its signs."""
        f = self.rom.events[self.rom.zone(z)['event']]
        if len(f) < 8:
            return [], [], [], []
        nbg, nnpc, ncon, npos = f[4:8]
        off, npcs, pos, doors, signs = 8 + nbg * 0x14, [], [], [], []
        for i in range(nbg):
            h = struct.unpack_from('<4H', f, 8 + i * 0x14)
            if h[3] == 0:
                x, zz = struct.unpack_from('<II', f, 8 + i * 0x14 + 8)
                signs.append(dict(script=h[0], x=x, z=zz))
        for i in range(nnpc):
            r = off + i * 0x24
            h = struct.unpack_from('<10H', f, r)
            if struct.unpack_from('<I', f, r + 0x18)[0] == 0:
                x, zz = struct.unpack_from('<HH', f, r + 0x1C)
                npcs.append(dict(idx=i, obj=h[0], code=h[1], flag=h[4], script=h[5], dir=h[6], x=x, z=zz))
        off += nnpc * 0x24
        for i in range(ncon):
            r = off + i * 0x14
            if struct.unpack_from('<H', f, r + 6)[0] == 0:
                x, _y, zz, sx, sz = struct.unpack_from('<hhhHH', f, r + 8)
                zone, _exit, turn = struct.unpack_from('<HHB', f, r)
                doors.append(dict(x=x // 16, z=zz // 16, w=max(sx, 1), h=max(sz, 1), to=zone, dir={1: 0, 2: 1, 3: 2, 4: 3}.get(turn, 1)))
        off += ncon * 0x14
        for i in range(npos):
            s = struct.unpack_from('<9H', f, off + i * 0x16)
            if s[4] == 0:
                pos.append(dict(script=s[0], val=s[1], work=s[2], x=s[5], z=s[6], w=s[7], h=s[8]))
        return npcs, pos, doors, signs

    def scenes(self, z):
        """{script: (event work, value)}: the scripts that start as the player
        walks in (the zone's scene table)."""
        sp = struct.unpack_from('<H', self.rom.zh, z * 48 + 8)[0]
        out = {}
        if sp >= len(self.rom.scripts):
            return out
        f, o = self.rom.scripts[sp], 0
        while o + 6 <= len(f):
            k, = struct.unpack_from('<H', f, o)
            if k == 0:
                break
            if k == 1:
                q = o + 6 + struct.unpack_from('<i', f, o + 2)[0]
                while q + 6 <= len(f):
                    w, e, s = struct.unpack_from('<3H', f, q)
                    if w == 0:
                        break
                    out.setdefault(s, (w, e))
                    q += 6
            o += 6
        return out

    def loads(self, z):
        """The scripts that run before the zone is shown (they put people in
        their places): the zone change's, the field's."""
        sp = struct.unpack_from('<H', self.rom.zh, z * 48 + 8)[0]
        out = {}
        f, o = (self.rom.scripts[sp], 0) if sp < len(self.rom.scripts) else (b'', 0)
        while o + 6 <= len(f):
            k, n = struct.unpack_from('<HH', f, o)
            if k == 0:
                break
            if k != 1:
                out[k] = n
            o += 6
        return [out[k] for k in (2, 4) if k in out]

    def setters(self):
        """{(event work, value): the zones whose scripts set it}."""
        if not hasattr(self, 'set_by'):
            self.set_by = {}
            for z in range(self.rom.nzones):
                sid = self.script_file(z)
                f = self.rom.scripts[sid] if sid < len(self.rom.scripts) else b''
                for e in entries(f):
                    for c, a, _q in decode(f, e)[0].values():
                        if NAME[c] == 'SCRIPT_WORK_CmdLoadWorkConst':
                            self.set_by.setdefault(tuple(a), set()).add(z)
        return self.set_by

    def story(self, cond, depth=0, met=()):
        """{event flag: True set, False reset} as a scene that starts at this
        (event work, value) finds them: what the script that set that value
        did, over what the scripts before it did (a set flag hides the
        characters that have it)."""
        if not hasattr(self, 'writers'):
            self.writers = {}           # (work, value) -> [(flags, its own condition)]
            for z in range(self.rom.nzones):
                sid = self.script_file(z)
                f = self.rom.scripts[sid] if sid < len(self.rom.scripts) else b''
                pos, walkin = self.events(z)[1], self.scenes(z)
                for i, e in enumerate(entries(f)):
                    flags, sets = {}, []
                    ins = decode(f, e)[0]
                    for o in sorted(ins):
                        c, a, _q = ins[o]
                        if NAME[c] in ('SCRIPT_WORK_CmdSetEventFlag', 'SCRIPT_WORK_CmdResetEventFlag') and a[0] < 0x4000:
                            flags[a[0]] = NAME[c].endswith('SetEventFlag') and not NAME[c].endswith('ResetEventFlag')
                        elif NAME[c] == 'SCRIPT_WORK_CmdLoadWorkConst':
                            sets.append(tuple(a))
                    own = {(p['work'], p['val']) for p in pos if p['script'] == i + 1 and p['work']}
                    if i + 1 in walkin:
                        own.add(walkin[i + 1])
                    for s in sets:
                        self.writers.setdefault(s, []).append((flags, tuple(sorted(own))))
        if depth > 12 or cond in met:
            return {}
        out = {}
        for flags, own in self.writers.get(cond, []):
            got = {}
            for c in own:
                got.update(self.story(c, depth + 1, met + (cond,)))
            got.update(flags)
            # (several scripts set the value, one after the other or one
            # instead of the other: all but what they contradict each other in)
            for k, v in got.items():
                out[k] = v if out.get(k, v) == v else None
        return {k: v for k, v in out.items() if v is not None}

    def arrival(self, z, d):
        """Where the player stands once out of a door: outdoors a step out of it."""
        out = struct.unpack_from('<H', self.rom.mats[self.rom.zone(z)['matrix']], 0)[0] == 1
        dx, dz = ((0, -1), (0, 1), (-1, 0), (1, 0))[d['dir']]
        return (d['x'] + dx, d['z'] + dz) if out else (d['x'], d['z'])

    def oddness(self, z, at, r):
        """How odd a scene looks from a start: the steps over tiles nobody can
        stand on, then how far from the others' first places."""
        g, bad = self.ground(z), 0
        for x in r.acts:
            if x['kind'] == 'W':
                for a, b in zip(x['pts'], x['pts'][1:]):
                    bad += a[:2] != b[:2] and b[5] != 'f' and g.get(b[:2], ('blocked',))[0] == 'blocked'
        far = [abs(at[0] - x['pts'][0][0]) + abs(at[1] - x['pts'][0][1]) for x in r.acts if x['kind'] != 'C' and x['obj'] != PLAYER]
        return bad, min(far, default=0)

    def arrivals(self, z, cond, doors):
        """The places the player may come in by for a scene that a story value
        starts: where a script that sets it sends the player, else the doors
        nearest (through other rooms) to the zones that set it, else every door."""
        if not hasattr(self, 'ways_out'):
            self.ways_out, self.warps = {}, {}
            for y in range(self.rom.nzones):
                self.ways_out[y] = {d['to'] for d in self.events(y)[2]}
                sid = self.script_file(y)
                f = self.rom.scripts[sid] if sid < len(self.rom.scripts) else b''
                for e in entries(f):
                    for c, a, _q in decode(f, e)[0].values():
                        if NAME[c].startswith('SCRCMD_WarpToPosition') and max(a) < 0x4000:
                            k = 3 if NAME[c].endswith('3D') else 2
                            self.warps.setdefault((y, a[0]), set()).add((a[1], a[k], a[k + 1] if len(a) > k + 1 else 1))
        by = self.setters().get(cond, set()) - {z}
        sent = {w for y in by for w in self.warps.get((y, z), ())}
        if sent:
            return [((x, zz), d if d < 4 else 1, -1) for x, zz, d in sorted(sent)], len(sent) > 1
        near = {}
        for d in doors:
            seen, edge, k = {z, d['to']}, {d['to']}, 0
            while edge and not edge & by and k < 6:
                edge = {n for y in edge for n in self.ways_out.get(y, ()) if n not in seen}
                seen |= edge
                k += 1
            near.setdefault(k if edge & by else 99, []).append(d)
        way = near[min(near)] if near else []
        return [(self.arrival(z, d), d['dir'], -1) for d in way[:24]], len(way) != 1

    def camera(self, z):
        h = struct.unpack_from('<H', self.rom.zh, z * 48 + 0x1C)[0]
        at = ((h >> 9) & 0x7F) * 0x2C
        v = struct.unpack_from('<11i', self.cams, at)
        fov = struct.unpack_from('<H', self.cams, at + 0x12)[0]
        return (v[0], math.radians((v[1] & 0xFFFF) * 360 / 65536), math.radians((v[2] & 0xFFFF) * 360 / 65536),
                math.radians(fov * 360 / 65536), v[9] / 4096 if v[7] else 4.0)

    def ground(self, z):
        m = self.rom.zone(z)['matrix']
        if m not in self.ground_of:
            mat, t, zs = self.rom.mats[m], {}, {z}
            w, h = struct.unpack_from('<HH', mat, 4)
            if struct.unpack_from('<H', mat, 0)[0] == 1:
                zs = set(struct.unpack_from('<%dI' % (w * h), mat, 8 + 4 * w * h)) & set(range(self.rom.nzones))
            for q in zs:
                t.update(self.rom.tiles(q))
            self.ground_of[m] = t
        return self.ground_of[m]


def seen(view, t, aspect, half=12, tall=32, up=0):
    """Does a screen of this shape show a character on tile t (two tiles tall,
    a tile and a half wide)?  view: the camera's pitch, yaw, distance and the
    point it looks at (map units, height over the ground), and its field of
    view (half, radians); up: how high it flies."""
    p, yw, dist, x, y, z, fov = view
    at = (x, y, z)
    eye = (at[0] + dist * math.cos(p) * math.sin(yw), at[1] + dist * math.sin(p), at[2] + dist * math.cos(p) * math.cos(yw))
    f = [at[i] - eye[i] for i in range(3)]
    n = math.sqrt(sum(x * x for x in f))
    f = [x / n for x in f]
    n = math.hypot(f[2], f[0])
    r = (-f[2] / n, 0, f[0] / n)
    u = (r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0])

    def on(q):
        w = [q[i] - eye[i] for i in range(3)]
        zc = sum(w[i] * f[i] for i in range(3))
        if zc <= 1:
            return None
        k = 1 / (zc * math.tan(fov))
        return sum(w[i] * r[i] for i in range(3)) * k, sum(w[i] * u[i] for i in range(3)) * k

    x, z = t[0] * 16 + 8, t[1] * 16 + 8
    lo, hi, a, b = on((x, up, z)), on((x, up + tall, z)), on((x - half, up, z)), on((x + half, up, z))
    return bool(lo and hi) and b[0] > -aspect and a[0] < aspect and hi[1] > -1 and lo[1] < 1


# ---------------------------------------------------------------- one script

COND = ((1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (0, 1, 1), (1, 0, 1))   # ov010 d_021705DC: below, equal, above
COMPARE = (lambda a, b: a < b, lambda a, b: a == b, lambda a, b: a > b, lambda a, b: a <= b, lambda a, b: a >= b,
           lambda a, b: a != b, lambda a, b: a == 1 or b == 1, lambda a, b: a == 1 and b == 1)
ALU = {'SCRIPT_WORK_CmdAdd': lambda a, b: a + b, 'SCRIPT_WORK_CmdSub': lambda a, b: a - b,
       'SCRIPT_WORK_CmdMul': lambda a, b: a * b, 'SCRIPT_WORK_CmdDiv': lambda a, b: a // b if b else 0}
WORK = {'SCRIPT_WORK_CmdAddWork': lambda a, b: a + b, 'SCRIPT_WORK_CmdSubWork': lambda a, b: a - b,
        'SCRIPT_WORK_CmdMulWork': lambda a, b: a * b, 'SCRIPT_WORK_CmdDivWork': lambda a, b: a // b if b else 0,
        'SCRIPT_WORK_CmdModWork': lambda a, b: a % b if b else 0, 'SCRIPT_WORK_CmdAndWork': lambda a, b: a & b,
        'SCRIPT_WORK_CmdOrWork': lambda a, b: a | b, 'SCRIPT_WORK_CmdLoadWorkConst': lambda a, b: b,
        'SCRIPT_WORK_CmdCopyWork': lambda a, b: b, 'SCRIPT_WORK_CmdLoadWorkValue': lambda a, b: b}
PATHS = 48                          # ways through a script followed per tile
STEPS = 4000                        # commands a way


def dir_of(v):
    return v if v is not None and 0 <= v < 4 else -1


class Camera:
    """The field's camera in a scene (ov021 field_camera.c): it follows the
    player until a script stops it or moves it; a move goes straight from the
    view it is at to another.  Heights are over the ground (a script's own
    height counts from it)."""

    def __init__(self, setting):
        dist, pitch, yaw, self.fov, self.lift = setting
        self.home = (pitch, yaw, dist)
        self.follow, self.view, self.move, self.saved, self.end = True, None, None, None, 0

    def at(self, t, player):
        """(pitch, yaw, distance, x, y, z) at frame t."""
        here = self.home + (player[0] * 16 + 8, 0.0, player[1] * 16 + 8)
        if self.move:
            t0, n, a, b = self.move
            b = here if b is None else b
            k = min(max((t - t0) / n, 0.0), 1.0)
            return tuple(p + (q - p) * k for p, q in zip(a, b))
        return here if self.follow or self.view is None else self.view

    def seen_from(self, t, player):
        p, yw, d, x, y, z = self.at(t, player)
        return p, yw, d, x, y + self.lift, z, self.fov

    def go(self, t, player, goal, frames):
        self.move = (t, max(frames, 1), self.at(t, player), goal)
        self.end = t + frames


class Run:
    """One way through a script.  What the script cannot know here (a flag, an
    answer) is None, and a jump that asks it goes both ways."""

    flown = 0

    def __init__(self, npcs, player, facing, work, setting):
        self.who = {n['obj']: dict(x=n['x'], z=n['z'], on=True) for n in npcs}
        self.index, self.loading = {n['idx']: n['obj'] for n in npcs}, False
        self.p, self.facing = list(player), facing
        self.var, self.stack, self.flag = dict(work), [], None
        self.fade, self.dark, self.t, self.busy, self.acts, self.calls, self.spoke = 0, False, 0, 0, [], [], set()
        self.ica = None                 # (who flies, the player's tile when that began)
        self.seen, self.steps, self.notes, self.cam = {}, 0, set(), Camera(setting)

    def copy(self):
        r = copy.copy(self)
        r.who = {k: dict(v) for k, v in self.who.items()}
        r.p, r.var, r.stack = list(self.p), dict(self.var), list(self.stack)
        r.acts, r.calls, r.seen, r.notes, r.cam = list(self.acts), list(self.calls), dict(self.seen), set(self.notes), copy.copy(self.cam)
        r.spoke = set(self.spoke)
        return r

    def value(self, v):
        return v if v < 0x4000 else self.var.get(v)

    def act(self, kind, obj, off, pts):
        self.acts.append(dict(kind=kind, obj=obj, off=off, t=self.t, pts=pts, dark=self.dark, p=tuple(self.p),
                              view=self.cam.seen_from(self.t, self.p)))

    def camera(self, off, mode, frames=0, goal=None):
        """mode: s it stays where it is, m it moves to goal, d back to the player, f it follows again; b the
        screen goes black, c clear."""
        g = goal or (0, 0, 0, 0, 0, 0)
        self.acts.append(dict(kind='C', obj=-1, off=off, t=self.t, pts=[(mode, frames) + tuple(g)], dark=self.dark, p=tuple(self.p), view=None))


def step(r, f, ents, o):
    """One command; returns the next offsets (two when the jump is unknown)."""
    c = struct.unpack_from('<H', f, o)[0]
    q, a = o + 2, []
    for t in ARGS[c]:
        a.append(struct.unpack_from(FORM[t], f, q)[0])
        q += SIZE[t]
    n = NAME[c]
    if c == JUMP:
        return [q + a[0]]
    if c == CALL:
        r.calls.append(q)
        return [q + a[0]]
    if n == 'SCRIPT_WORK_CmdReturn':
        return [r.calls.pop()] if r.calls else []
    if n == 'SCRIPT_WORK_CmdChangeScript' or n == 'SCRIPT_WORK_CmdCallScript':
        own = 1 <= a[0] <= len(ents)
        if n == 'SCRIPT_WORK_CmdCallScript':
            if not own:
                return [q]          # (a shared script: an item, a healing)
            r.calls.append(q)
        return [ents[a[0] - 1]] if own else []
    if n in ('SCRIPT_WORK_CmdEnd', 'SCRIPT_WORK_CmdHalt'):
        return [r.calls.pop()] if r.calls and n == 'SCRIPT_WORK_CmdEnd' else []
    if n == 'SCRIPT_WORK_CmdIfJump' or n == 'SCRIPT_WORK_CmdIfCall':
        if a[0] == 0xFF:
            v = r.stack.pop() if r.stack else None
            take = None if v is None else v != 1
        else:
            take = None if r.flag is None or a[0] >= 6 else COND[a[0]][r.flag] == 1
        yes = q + a[1]
        if n == 'SCRIPT_WORK_CmdIfCall':
            if take is None:
                return [q, ('call', yes, q)]
            if take:
                r.calls.append(q)
        return [yes] if take else [q] if take is False else [q, yes]
    if n == 'SCRIPT_WORK_CmdPushConst':
        r.stack.append(a[0])
    elif n == 'SCRIPT_WORK_CmdPushWorkValue':
        r.stack.append(r.value(a[0]))
    elif n == 'SCRIPT_WORK_CmdPushEventFlag':
        r.stack.append(None)
    elif n == 'SCRIPT_WORK_CmdPopToWork':
        r.var[a[0]] = r.stack.pop() if r.stack else None
    elif n == 'SCRIPT_WORK_CmdPopDiscard':
        r.stack and r.stack.pop()
    elif n in ALU or n == 'SCRIPT_WORK_CmdCompareStack':
        y = r.stack.pop() if r.stack else None
        x = r.stack.pop() if r.stack else None
        fn = ALU[n] if n in ALU else COMPARE[a[0]] if a[0] < 8 else (lambda x, y: 0)
        if x is None or y is None:
            # (a part that is known decides some: anything or true, anything and false)
            known = x if y is None else y
            v = None
            if n not in ALU and known is not None and a[0] == 6 and known == 1:
                v = 1
            if n not in ALU and known is not None and a[0] == 7 and known != 1:
                v = 0
            r.stack.append(v)
        else:
            r.stack.append(int(fn(x, y)))
    elif n == 'SCRIPT_WORK_CmdCompareWorkConst' or n == 'SCRIPT_WORK_CmdCompareWorks':
        x = r.var.get(a[0])
        y = a[1] if n.endswith('Const') else r.var.get(a[1])
        r.flag = None if x is None or y is None else 0 if x < y else 1 if x == y else 2
    elif n in WORK:
        x = r.var.get(a[0])
        y = a[1] if n.endswith('LoadWorkConst') else r.var.get(a[1]) if n.endswith('CopyWork') else r.value(a[1])
        load = 'Load' in n or 'Copy' in n
        r.var[a[0]] = None if y is None or (x is None and not load) else WORK[n](x, y) & 0xFFFF
    elif n == 'SCRCMD_FLDMMDL_GetPlayerGridPos':
        r.var[a[0]], r.var[a[1]] = r.p
    elif n == 'SCRCMD_FLDMMDL_GetPlayerDir':
        r.var[a[0]] = r.facing
    elif n == 'SCRCMD_FLDMMDL_GetMmdlGridPos':
        w = r.who.get(r.value(a[0]))
        r.var[a[1]], r.var[a[2]] = (w['x'], w['z']) if w else (None, None)
    elif c == BRIGHT or c in DARK or c in LIGHT:
        # (arm9 fade.c at the field's 30 frames: two levels a step, a step each
        # a[3] + 1 frames; the named fades' own length is not read, 16)
        k = a[3] // 2 + 1 + (abs(a[2] - a[1]) // 2 - 1) * (a[3] + 1) if c == BRIGHT and a[3] < 64 else 16
        r.camera(o, 'b' if (a[2] == 16 if c == BRIGHT else c in DARK) else 'c', k)
        r.dark = a[2] == 16 if c == BRIGHT else c in DARK
        r.fade = r.t + k
        if c != BRIGHT:
            r.t += 16
    elif c == WAIT:
        r.t += a[0] if a[0] < 600 else 30
    elif c == ANIME_WAIT:
        r.t = max(r.t, r.busy)
    elif n == 'SCRCMD_SCREENEFFECTS_WaitBrightness':
        r.t = max(r.t, r.fade)
    elif 'Msg' in n and 'Win' in n:
        r.t += 45
        if 'BalloonWinMsg' in n and 'Target' not in n:
            r.spoke |= set(a[2:4])      # (who speaks: third or fourth, by the command)
    elif n == 'SCRCMD_PROC_FLD_WaitCameraIdle':
        r.t = max(r.t, r.cam.end)
    elif n == 'SCRCMD_PROC_FLD_SaveCamera':
        r.cam.saved = r.cam.at(r.t, r.p)
    elif n == 'SCRCMD_PROC_FLD_StopCameraTargetTrace':
        r.cam.view, r.cam.move, r.cam.follow = r.cam.at(r.t, r.p), None, False
        r.camera(o, 's')
    elif n == 'SCRCMD_PROC_FLD_StartCameraMoveFromStream':
        goal = (a[0] * math.tau / 65536, a[1] * math.tau / 65536, a[2] / 4096, a[3] / 4096, a[4] / 4096, a[5] / 4096)
        r.cam.go(r.t, r.p, goal, a[6])
        r.camera(o, 'm', a[6], goal)
    elif n == 'SCRCMD_PROC_FLD_StartCameraMoveToSaved' and r.cam.saved:
        r.cam.go(r.t, r.p, r.cam.saved, a[0])
        r.camera(o, 'm', a[0], r.cam.saved)
    elif n == 'SCRCMD_PROC_FLD_StartCameraMoveToSetting':
        r.cam.go(r.t, r.p, None, a[0])
        r.camera(o, 'd', a[0])
    elif n == 'SCRCMD_PROC_FLD_ResumeCameraTargetTrace':
        r.cam.follow, r.cam.move = True, None
        r.camera(o, 'f')
    elif 'Camera' in n and 'Shake' not in n and 'Restore' not in n:
        r.notes.add('camera')
    elif n.startswith('SCRCMD_WarpTo'):
        return []
    elif c == ANIME:
        obj = r.value(a[0])
        me = obj == PLAYER
        w = None if obj is None else r.who.get(obj)
        if obj is None:
            r.notes.add('unknown character')
        elif me or w:
            x, z = r.p if me else (w['x'], w['z'])
            pts, hide = [(x, z, 0, 0, -1, '-')], 0
            for code, k in moves(f, q + a[1]) or []:
                for _ in range(max(k, 1)):
                    dx, dz, fr = delta(code)
                    x, z = x + dx, z + dz
                    hide = 1 if MOVE[code] == 'VanishOn' else 0 if MOVE[code] == 'VanishOff' else hide
                    pts.append((x, z, fr, hide) + pose(code))
            r.act('W', obj, o, pts)
            r.busy = max(r.busy, r.t + sum(p[2] for p in pts))
            if me:
                r.p = [x, z]
            else:
                w.update(x=x, z=z)
    elif n == 'SCRCMD_CreateMmdlIcaProc':
        r.ica = (r.value(a[0]), tuple(r.p))
    elif n == 'SCRCMD_StartMmdlIcaAnime' and r.ica and r.who.get(r.ica[0]) and r.value(a[0]) is not None:
        obj, at = r.ica
        w = r.who[obj]
        pts = [(w['x'], w['z'], 0, 0, -1, '-')]
        for dx, dy, dz, d in Run.flights[r.value(a[0])]:
            fx, fz = at[0] * 16 + 8 + dx, at[1] * 16 + 8 + dz
            pts.append((int(fx // 16), int(fz // 16), 1, 0, d, 'f', round(fx, 1), round(dy, 1), round(fz, 1)))
        r.act('W', obj, o, pts)
        r.flown = r.t + len(pts) - 1
        w.update(x=pts[-1][0], z=pts[-1][1], up=pts[-1][7])
    elif n == 'SCRCMD_WaitMmdlIcaAnime':
        r.t = max(r.t, r.flown)
    elif c == DELETE:
        w = r.who.get(r.value(a[0]))
        if w and w['on']:
            r.act('D', r.value(a[0]), o, [(w['x'], w['z'], 0, 1, -1, '-')])
            r.acts[-1]['up'] = w.get('up', 0)
            w['on'] = False
    elif c == PLACE:
        obj, x, z = r.value(a[0]), r.value(a[1]), r.value(a[3])
        if None not in (obj, x, z):
            w = r.who.get(obj)
            fr = (w['x'], w['z']) if w and w['on'] else (x, z)
            r.act('J', obj, o, [fr + (0, 0, -1, '-'), (x, z, 0, 0, dir_of(r.value(a[4])), '-')])
            r.who.setdefault(obj, dict(on=True)).update(x=x, z=z)
    elif c == ADD:
        x, z, obj = r.value(a[0]), r.value(a[1]), r.value(a[3])
        if None not in (x, z, obj):
            r.act('N', obj, o, [(x, z, a[4] if a[4] < 0x4000 else 0, 0, dir_of(r.value(a[2])), '-')])
            r.who[obj] = dict(x=x, z=z, on=True)
    elif n == 'SCRCMD_WORK_CmdSetNpcGridPos':
        obj, v = r.index.get(r.value(a[0])), [r.value(k) for k in a[1:]]
        if obj is not None and None not in v:
            r.who[obj].update(x0=v[1], z0=v[3], d0=v[0])
            if r.loading or not r.who[obj]['on']:
                r.who[obj].update(x=v[1], z=v[3])
    elif c == ADD_OWN:
        obj = r.value(a[0])
        w = r.who.get(obj)
        if w:
            if not w['on'] and 'x0' in w:
                w['x'], w['z'] = w['x0'], w['z0']
            r.act('N', obj, o, [(w['x'], w['z'], 0, 0, -1, '-')])
            w['on'] = True
    else:
        for t, v in zip(ARGS[c], a):
            if t == 'p':
                r.var[v] = None     # (an answer, a flag, something read)
    return [q]


def ways(f, ents, start, npcs, player, facing, work, setting, quiet=0):
    """The ways through a script from one start, those that look the same once."""
    first = Run(npcs, player, facing, work, setting)
    first.loading = bool(quiet)
    for n in npcs:
        first.who[n['obj']].update(x0=n['x'], z0=n['z'], d0=n['dir'])
    todo, out, met, spent = [(start, first)], {}, set(), 0
    while todo and len(out) < PATHS and spent < 60000:
        o, r = todo.pop()
        while True:
            r.steps += 1
            spent += 1
            if r.steps > STEPS or r.seen.get(o, 0) >= 3 or o < 0 or o + 2 > len(f):
                break
            r.seen[o] = r.seen.get(o, 0) + 1
            nxt = step(r, f, ents, o)
            if not nxt:
                break
            if len(nxt) > 1:            # (an unknown jump met again in the same state leads nowhere new)
                state = (o, r.flag, tuple(r.p), tuple(r.calls), tuple(r.stack), len(r.acts), r.acts[-1]['off'] if r.acts else 0,
                         tuple(sorted((k, v['x'], v['z'], v['on']) for k, v in r.who.items())),
                         tuple(sorted((k, v) for k, v in r.var.items() if v is not None)))
                if state in met:
                    break
                met.add(state)
            for other in nxt[1:]:
                if len(todo) < 400:
                    k = r.copy()
                    if isinstance(other, tuple):
                        k.calls.append(other[2])
                        other = other[1]
                    todo.append((other, k))
            o = nxt[0]
        # (ways that differ in a fade alone look the same)
        key = tuple((x['kind'], x['obj'], x['off'], tuple(x['pts']), x['dark']) for x in r.acts if not (x['kind'] == 'C' and x['pts'][0][0] in 'bc'))
        moved = any(x['kind'] in 'NDJ' or (x['kind'] == 'W' and len({p[:2] + p[3:4] for p in x['pts']}) > 1) for x in r.acts)
        if (quiet or moved) and key not in out:
            out[key] = r
    return list(out.values())


def flagged(x):
    """The narrowest screen that shows what the DS hides in this act, '' for
    none.  On the DS a character counts as shown when its middle is."""
    if x['dark'] or x['kind'] == 'C' or (x['kind'] == 'W' and not x.get('last')):
        return ''
    if x['kind'] == 'J' and x['pts'][0][:2] == x['pts'][1][:2]:
        return ''
    pts = x['pts'][-1:] if x['kind'] == 'W' else x['pts']
    show = [any(seen(x['view'], p[:2], asp, *((0, 16) if i == 0 else (12, 32)), up=x.get('up', 0)) for p in pts) for i, (_, asp) in enumerate(VIEWS)]
    return '' if show[0] or not show[-1] else VIEWS[show.index(True)][0]


def stays(r, npcs):
    """Marks the walks that end a character's part while it still stands there:
    off the DS screen nobody saw it stay, a wide screen does.  Only those that
    are not always there (an event flag hides them in a part of the story, or
    the scene added them)."""
    flag = {n['obj']: n['flag'] for n in npcs}
    for x in r.acts:
        if x['kind'] == 'N':
            flag[x['obj']] = 1
    for i, x in enumerate(r.acts):
        if x['kind'] == 'W' and x['obj'] != PLAYER and flag.get(x['obj']) and not x['pts'][-1][3] and x['pts'][0][:2] != x['pts'][-1][:2]:
            later = [y for y in r.acts[i + 1:] if y['obj'] == x['obj'] and (y['kind'] != 'W' or y['pts'][0][:2] != y['pts'][-1][:2] or y['pts'][-1][3])]
            x['last'] = not later


# ---------------------------------------------------------------- the commands

ANIME_TABLE = 0x021D7F68            # ov021 sBlactAnimeTable: 30 rows of (lists, how many)


def animations(data):
    """How the game animates a character: for each animation id, speed and
    facing, the cells of its sheet and how many frames each shows ("P" lines:
    id, list, cell:frames ...; a list is speed * 4 + facing, speed 0 standing)."""
    root = os.path.dirname(os.path.abspath(data))
    y9 = open(os.path.join(root, 'y9.bin'), 'rb').read()
    base = [struct.unpack_from('<I', y9, i + 4)[0] for i in range(0, len(y9), 32) if struct.unpack_from('<I', y9, i)[0] == 21][0]
    ov = open(os.path.join(root, 'overlays_dec', 'y9_0021.bin'), 'rb').read()
    out = []
    for i in range(30):
        lists, n = struct.unpack_from('<II', ov, ANIME_TABLE - base + 8 * i)
        for k in range(min(n, 52)):
            at, cells = struct.unpack_from('<I', ov, lists - base + 4 * k)[0] - base, []
            while len(cells) < 16:
                cell, frames = struct.unpack_from('<HH', ov, at)
                if cell & 0x3FFF >= 0x3FF0:     # 0x3FFC again from the first, 0x3FFF stop
                    break
                cells.append('%d:%d' % (cell, frames))
                at += 4
            out.append('P\t%d\t%d\t%s' % (i, k, ' '.join(cells)))
    return out


def scene_lines(game, data):
    """The lines of scenes.tsv, and how many scenes, moments and versions there are."""
    rom, out, count = game.rom, animations(data), dict(scenes=0, hidden=0, versions=0, moments=0)
    for z in range(rom.nzones):
        sid = game.script_file(z)
        if sid >= len(rom.scripts):
            continue
        f = rom.scripts[sid]
        ents = entries(f)
        npcs, pos, doors, signs = game.events(z)
        walkin, cam, load = game.scenes(z), game.camera(z), game.loads(z)
        for i, e in enumerate(ents):
            trig = [p for p in pos if p['script'] == i + 1]
            talk = [m for m in npcs if m['script'] == i + 1]
            starts, guess, sign = [], 0, [b for b in signs if b['script'] == i + 1]     # (tile, facing, trigger index)
            work = {}
            if trig:
                how = 'You step on the marked tiles'
                for k, t in enumerate(trig):
                    starts += [((t['x'] + a, t['z'] + b), None, k) for b in range(min(t['h'], 12)) for a in range(min(t['w'], 12))]
            elif talk or sign:
                how = 'You talk to character %d' % talk[0]['obj'] if talk else 'You use a sign or an object'
                t, g = (talk or sign)[0], game.ground(z)
                for d, (dx, dz) in enumerate(((0, 1), (0, -1), (1, 0), (-1, 0))):     # (facing up, down, left, right)
                    at = (t['x'] + dx, t['z'] + dz)
                    if g.get(at, ('',))[0] == 'open':
                        starts.append((at, d, -1))
                starts = starts or [((t['x'], t['z'] + 1), 0, -1)]
            elif i + 1 in walkin:
                # the story value that starts it is set somewhere: the player
                # comes from there, by the door that leads to it
                guess, how = 1, 'Starts when you walk in'
                work = {walkin[i + 1][0]: walkin[i + 1][1]}
                starts, unsure = game.arrivals(z, walkin[i + 1], doors)
                guess = 1 if unsure else 0
                starts = starts or [((n['x'], n['z'] + 1), None, -1) for n in npcs[:1]]
            elif i + 1 not in load and any(v[0] in (ANIME, ADD, ADD_OWN, DELETE, PLACE) for v in decode(f, e)[0].values()):
                guess, how = 1, 'How it starts is not known'
                first = [n for n in npcs if any(v[0] == ANIME and v[1][0] == n['obj'] for v in decode(f, e)[0].values())] or npcs
                starts = [((n['x'], n['z'] + 1), 0, -1) for n in first[:4]] + [(game.arrival(z, d), d['dir'], -1) for d in doors[:24]]
            if not starts:
                continue
            versions = {}
            for at, facing, k in starts:
                w = {trig[k]['work']: trig[k]['val']} if k >= 0 else work
                people = [npcs]
                for n in load:          # where the zone's own scripts put the people
                    if 1 <= n <= len(ents):
                        put = []
                        for who in people:
                            for r in ways(f, ents, ents[n - 1], who, at, facing, w, cam, 1)[:8] or [None]:
                                new = who if r is None else [dict(m, x=r.who[m['obj']]['x'], z=r.who[m['obj']]['z'], dir=r.who[m['obj']]['d0']) for m in who]
                                if new not in put:
                                    put.append(new)
                        people = put[:8]
                # which of the loading scripts' ways holds in this scene is
                # not known here (a story flag): the one that looks least odd
                alls = []
                for who in people:
                    rs = ways(f, ents, e, who, at, facing, w, cam)
                    if rs:
                        alls.append((min(game.oddness(z, at, r) for r in rs), len(alls), who, rs))
                for _, _, who, rs in sorted(alls, key=lambda v: v[:2])[:1]:
                    for r in rs:
                        r.people = who
                        stays(r, npcs)
                        key = tuple((x['kind'], x['obj'], x['off']) for x in r.acts)
                        versions.setdefault((at, k), []).append((r, key))
            if not versions:
                continue
            if guess or len(versions) > 1 and not trig and not talk and not sign:
                # where the player stands is not written down: of the places it
                # may be, the one from which nobody walks through walls, and
                # then the one nearest to the others
                best = min(versions.items(), key=lambda v: game.oddness(z, v[0][0], v[1][0][0]))
                versions = dict([best])
            allv = [(at, k, r) for (at, k), rs in versions.items() for r, _ in sorted(rs, key=lambda v: (-sum(flagged(x) != '' for x in v[0].acts), -len(v[0].acts)))[:6]]
            hid = sum(1 for _, _, r in allv for x in r.acts if flagged(x))
            # (a third of the steps through walls, or the player's own: the places are wrong here)
            odd = min(game.oddness(z, at, r)[0] / max(sum(a[:2] != b[:2] for x in r.acts if x['kind'] == 'W'
                                                          for a, b in zip(x['pts'], x['pts'][1:])), 1) for at, _, r in allv)
            guess = 2 if odd > 0.3 else guess
            count['scenes'] += 1
            count['hidden'] += hid > 0
            out.append('S\t%d\t%d\t%d\t%d\t%d\t%08x\t%s\t%s' % (z, sid, i + 1, guess, hid > 0, zlib.crc32(f), how, rom.name(z)))
            for t in trig:
                out.append('T\t%d\t%d\t%d\t%d\t%d\t%d' % (t['x'], t['z'], t['w'], t['h'], t['work'], t['val']))
            # a character with an event flag stands there in a part of the
            # story only: it is shown when the scene itself uses it
            used = {x['obj'] for _, _, r in allv for x in r.acts} | {v for _, _, r in allv for v in r.spoke} | {m['obj'] for m in talk}
            for d in doors:
                out.append('O\t%d\t%d\t%d\t%d' % (d['x'], d['z'], d['w'], d['h']))
            story = {}
            for c in ([(p['work'], p['val']) for p in trig] if trig else list(work.items())):
                story.update(game.story(c))
            met = set()
            for at, k, r in allv:
                count['versions'] += 1
                out.append('V\t%d\t%d\t%d\t%s' % (at[0], at[1], k, ' '.join(sorted(r.notes)) or '-'))
                for m in r.people:
                    gone = story.get(m['flag'])
                    if m['flag'] == 0 or m['obj'] in used or gone is False:
                        out.append('A\t%d\t%d\t%d\t%d\t%d' % (m['obj'], m['code'], m['x'], m['z'], m['dir']))
                for x in r.acts:
                    fl = flagged(x)
                    if fl:
                        met.add((x['off'], x['obj']))
                    if x['kind'] == 'C':
                        out.append('C\t-1\t%d\t%d\t%d,%d\t-\t%s,%d,%.5f,%.5f,%.3f,%.3f,%.3f,%.3f' % (
                            (x['off'], x['t']) + x['p'] + x['pts'][0]))
                        continue
                    out.append('%s\t%d\t%d\t%d\t%d,%d\t%s\t%s' % (x['kind'], x['obj'], x['off'], x['t'], x['p'][0], x['p'][1], fl or '-',
                               ';'.join(','.join(str(v) for v in p) for p in x['pts'])))
            count['moments'] += len(met)
    return out, count


def gen(args):
    out, count = scene_lines(Game(args.data), args.data)
    with open(args.out, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(out) + '\n')
    print('%(scenes)d scenes (%(hidden)d with something a wide screen shows and the DS does not: %(moments)d moments), %(versions)d versions' % count)
    return 0


HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = os.path.join(HERE, '..', 'engine', 'world', 'scene_walks.tsv')
INC = os.path.join(HERE, '..', 'engine', 'world', 'scene_walks_tsv.inc')


def up_code(frames, status):
    """The movement command that steps up at that pace (down, left and right
    follow it): what the scene editor's pace and draw status stand for."""
    names = ('DashUp%dF' if status >= 10 else 'WalkUp%dF') % frames
    for k, v in MOVE.items():
        if v == names:
            return k
    if frames == 2:                     # (two frames a tile: the game dashes left only)
        return up_code(2, 5)
    raise SystemExit('no movement command %s' % names)


def table(args):
    """The game's table from the lines the scene editor exports."""
    game = Game(args.data)
    out, files = [], {}
    rows = [t.rstrip('\n').split('\t') for t in open(args.rows, encoding='utf-8')]
    flies = {(f[1], f[6]) for f in rows if f[4] == 'f'}
    for f in rows:
        if f[4] == 'e' and (f[1], f[6]) in flies:       # (the same one, on a way that was not followed to its flight)
            f[4:] = ['f', f[5], f[6]]
        z, sid, crc, sn, kind, a = int(f[0]), int(f[1]), f[2], int(f[3]), f[4], f[5:]
        data = game.rom.scripts[sid]
        if '%08x' % zlib.crc32(data) != crc:
            raise SystemExit('script file %d is another one' % sid)
        files[sid] = 'F\t%d\t%d\t%s' % (sid, len(data), crc)
        # when the scene can start: the event work of its marked tiles or of
        # walking in; -1: the character it is told by is there
        trig = [(p['work'], p['val']) for p in game.events(z)[1] if p['script'] == sn]
        talk = [m['obj'] for m in game.events(z)[0] if m['script'] == sn]
        cond = trig[0] if trig else game.scenes(z).get(sn) or ((-1, talk[0]) if talk else None)
        n = [str(sid)]
        if kind == 'w':
            off, obj, x, zz, step, st, pts = a
            n += [off, obj, x, zz, str(up_code(int(step), int(st))), pts]
        elif kind == 'g':
            off, obj, x, zz, doff, k, step, st, steps, pts = a
            n += [off, obj, x, zz, doff, k, str(up_code(int(step), int(st))), steps, pts]
        elif kind == 'd':
            off, obj, x, zz, k, step, st, pts = a
            n += [off, obj, x, zz, k, str(up_code(int(step), int(st))), pts]
        elif kind == 'e':
            off, obj, x, zz, step, st, hold, pts = a
            n += [off, obj, x, zz, str(up_code(int(step), int(st))), hold, pts]
        elif kind == 'i':
            off, obj, step, st, d, pts = a
            n += [off, obj, str(up_code(int(step), int(st))), pts]
        elif kind == 'j':
            off, obj, x, zz, step, st, pts = a
            n += [off, obj, x, zz, str(up_code(int(step), int(st))), pts]
        elif kind == 'a':
            off, obj, x, zz, step, st, first, free, add, pts = a
            n += [off, obj, x, zz, str(up_code(int(step), int(st))), first, free, add, pts]
        elif kind in 'st':
            if cond is None:
                print('%s %d script %d: when it starts is not known, left out' % (game.rom.name(z), sid, sn))
                continue
            n = [str(sid), str(z)] + a + [str(cond[0]), str(cond[1])]
        else:                           # p f
            n += a
        out.append('\t'.join([kind] + n))
    codes = ['%d:%d:%d:%d' % ((k,) + delta(k)) for k in sorted(MOVE) if delta(k) != (0, 0, 0)]
    codes = ['M\t' + '\t'.join(codes[i:i + 14]) for i in range(0, len(codes), 14)]
    rows = ['# The scenes changed for wide screens: tools/scene_walks.py table, from the scene editor (docs/scene-walks.md).'] + codes + [
        files[k] for k in sorted(files)] + sorted(out, key=lambda t: (int(t.split('\t')[1]), t))
    with open(TABLE, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(rows) + '\n')
    with open(INC, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('/* Generated by tools/scene_walks.py from scene_walks.tsv; do not edit. */\n')
        for t in rows[1:]:
            fh.write('"%s\\n"\n' % t.replace('\t', '\\t'))
    print('%d lines for %d script files' % (len(out), len(files)))
    return 0


def tiles_of(way):
    """Every tile of a way given by its corners."""
    pts = [tuple(int(v) for v in p.split(',')) for p in way.split(';')]
    out = pts[:1]
    for x, z in pts[1:]:
        while out[-1] != (x, z):
            a, b = out[-1]
            out.append((a + (x > a) - (x < a), b) if a != x else (a, b + (z > b) - (z < b)))
    return out


def standing(people, acts, k, away):
    """{character: its tile} when act k begins, without those who walk while it does (their own steps are the game's)
    and those the table keeps out of view then: away[(who, command)], who waits to come in from an arrival on until its
    first walk, or who has walked off after that walk."""
    at, first = dict(people), acts[k]['t']
    last = first + sum(int(p[2]) for p in acts[k]['pts'])
    for i, x in enumerate(acts):
        p = x['pts']
        if x['kind'] == 'C' or x['obj'] == acts[k]['obj']:
            continue
        if x['t'] < first or (x['t'] == first and i < k and x['kind'] != 'W'):
            at.pop(x['obj'], None)
            if x['kind'] != 'D' and (x['obj'], x['off']) not in away:
                at[x['obj']] = (int(p[-1][0]), int(p[-1][1]))
        elif x['kind'] == 'W' and first <= x['t'] <= last and len({q[0] + ',' + q[1] for q in p}) > 1:
            at.pop(x['obj'], None)
    at.pop(acts[k]['obj'], None)
    return at


def check_ways(game, data, table):
    """The rows of the table whose way is not free, over every version of their scene."""
    scenes, cur = {}, None                  # script file -> [zone, script, version start, people, acts]
    for t in scene_lines(game, data)[0]:
        f = t.split('\t')
        if f[0] == 'S':
            head = int(f[1]), int(f[3])
        elif f[0] == 'V':
            cur = head + ((int(f[1]), int(f[2])), {PLAYER: (int(f[1]), int(f[2]))}, [])
            scenes.setdefault(int(game.script_file(head[0])), []).append(cur)
            for m in game.events(head[0])[0]:   # (an item on the ground may still lie there)
                if 7000 <= m['script'] < 8000:
                    cur[3][m['obj']] = (m['x'], m['z'])
        elif f[0] == 'A':
            cur[3][int(f[1])] = (int(f[3]), int(f[4]))
        elif f[0] in 'WNDJ':
            cur[4].append(dict(kind=f[0], obj=int(f[1]), off=int(f[2]), t=int(f[3]), p=tuple(int(v) for v in f[4].split(',')),
                               pts=[p.split(',') for p in f[6].split(';')]))
    table = list(dict.fromkeys(t.rstrip('\n') for t in open(table, encoding='utf-8')))
    away = {}
    for f in (t.split('\t') for t in table):
        if f[0] in ('a', 'g'):
            away.setdefault(int(f[1]), set()).add((int(f[3]), int(f[9] if f[0] == 'a' else f[2])))
    rows = bad = 0
    for t in table:
        f = t.split('\t')
        if f[0] not in tuple('waegdij') or len(f) < 5:
            continue
        rows += 1
        sid, off, obj, way, wrong = int(f[1]), int(f[2]), int(f[3]), tiles_of(f[-1]), set()
        door, joins = f[0] in 'gd' and 'd' in f[4:8], f[0] == 'j' or f[0] == 'g' and f[7] in 'jJ'
        spot = (int(f[4]), int(f[5])) if f[0] in 'waegd' and f[0] != 'd' else None
        found = [(v, k) for v in scenes.get(sid, []) for k, x in enumerate(v[4]) if x['off'] == off and x['obj'] == obj]
        same = [(v, k) for v, k in found if spot and (int(v[4][k]['pts'][0][0]), int(v[4][k]['pts'][0][1])) == spot]
        for v, k in same or found:
            ground, who = game.ground(v[0]), standing(v[3], v[4], k, away.get(sid, ()))
            who[PLAYER] = v[4][k]['p']
            wet = {ground.get(q, ('',))[0] for q in (way[0], way[-1])} | {ground.get(spot, ('',))[0]}
            for i, q in enumerate(way):
                kind = ground.get(q, ('no map',))[0]
                if kind in ('blocked', 'no map') and not (door and i == len(way) - 1):
                    wrong.add('%d,%d is %s' % (q + (kind,)))
                if kind == 'water' and 'water' not in wet:
                    wrong.add('%d,%d is water' % q)
                for o, at in who.items():
                    if at == q and obj != PLAYER and not (joins and i == len(way) - 1):
                        wrong.add('%d,%d is the tile of %s' % (q + ('the player' if o == PLAYER else 'character %d' % o,)))
        if not found:
            wrong.add('no such command in any scene')
        if wrong:
            bad += 1
            print('table: %s: %s' % (' '.join(f), '; '.join(sorted(wrong))))
    print('%d ways, %d not free' % (rows, bad))
    return bad


def check(args):
    game, n, bad, lists = Game(args.data), 0, 0, 0
    for i, f in enumerate(game.rom.scripts):
        for s, e in enumerate(entries(f)):
            ins, wrong = decode(f, e)
            n += 1
            for o, (c, a, q) in ins.items():
                if c == ANIME:
                    lists += 1
                    if moves(f, q + a[1]) is None:
                        wrong.append((o, 'not a movement list'))
            if wrong:
                bad += 1
                print('file %d script %d at %#x: %s' % (i, s + 1, wrong[0][0], wrong[0][1]))
    print('%d scripts, %d movement lists, %d scripts with a problem' % (n, lists, bad))
    bad += check_ways(game, args.data, args.table)
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    sub = ap.add_subparsers(dest='cmd', required=True)
    g = sub.add_parser('gen')
    g.add_argument('--data', required=True)
    g.add_argument('--out', default='scenes.tsv')
    g.set_defaults(fn=gen)
    c = sub.add_parser('check')
    c.add_argument('--data', required=True)
    c.add_argument('--table', default=TABLE)
    c.set_defaults(fn=check)
    t = sub.add_parser('table')
    t.add_argument('--data', required=True)
    t.add_argument('--rows', required=True)
    t.set_defaults(fn=table)
    args = ap.parse_args()
    return args.fn(args)


if __name__ == '__main__':
    sys.exit(main())
