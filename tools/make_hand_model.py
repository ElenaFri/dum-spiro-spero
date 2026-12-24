#!/usr/bin/env python3
"""Makes assets/models/hand.bin and hand_skin.jpg, the hand that draws.

The right arm of the MakeHuman base mesh (CC0) is put in the writing grip, and
in the same grip with the fingers open, subdivided once, and written with what
src/mesh.c needs to draw it: its skin, with creases, knuckles and nails painted
on, and how much of the surrounding light reaches each point.

Usage: tools/make_hand_model.py [--cache DIR]
Needs numpy and Pillow; downloads about 11 MB into the cache the first time.

Coordinates while posing are in centimetres, the ball of the pen at the origin:
x to the right, y away from the writer, z up.
"""
import argparse
import io
import json
import struct
import urllib.request
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
MPFB = ('https://raw.githubusercontent.com/makehumancommunity/mpfb2/'
        '30c159e4632ce72a6c0c6ec9650987cf432608cc/src/mpfb/data/')
SKIN_ZIP = ('https://files2.makehumancommunity.org/asset_packs/'
            'makehuman_system_assets/makehuman_system_assets_cc0.zip')
SKIN_NAME = ('skins/middleage_caucasian_female/'
             'middleage_lightskinned_female_diffuse.png')

# The pen as held in the hand: 62 degrees up from the horizontal on screen,
# seen 0.78 of its length (see hand_pen_foreshortening in src/hand.c).
PEN = np.array([0.78 * np.cos(np.radians(62)), 0.78 * np.sin(np.radians(62)), 0.0])
PEN[2] = np.sqrt(1.0 - PEN @ PEN)

# The writing grip, fitted to photographs of a hand holding a pen: turn and
# place of the wrist, then the flexion, abduction and twist of the joints
# (radians). t: thumb; f2 to f5: forefinger to little finger.
GRIP = {
    'rx': -0.134, 'ry': 0.010, 'rz': -0.132, 'wx': 8.52, 'wy': -5.73, 'wz': 5.52,
    't1f': -0.040, 't1a': -0.597, 't1t': -0.429, 't2f': -0.016, 't2a': 0.062, 't3f': -0.303,
    'f2m': 0.140, 'f2a': -0.400, 'f2p': 1.027, 'f2d': 0.446,
    'f3m': 1.026, 'f3a': 0.178, 'f3p': 0.681, 'f3d': 0.620,
    'f4m': 1.032, 'f4a': 0.044, 'f4p': 1.256, 'f4d': 0.451,
    'f5m': 1.534, 'f5a': 0.202, 'f5p': 1.430, 'f5d': 0.460,
}
# What the open hand adds to it.
OPEN = {'t1f': -0.22, 't1a': -0.12, 't2f': -0.10, 't3f': -0.05,
        'f2m': -0.10, 'f2p': -0.55, 'f2d': -0.30, 'f3m': -0.30, 'f3p': -0.30, 'f3d': -0.25,
        'f4m': -0.15, 'f4p': -0.15, 'f5m': -0.10}

# The forearm goes down and right on screen, at 42 degrees, rising a little.
FOREARM = np.array([np.cos(np.radians(42)), -np.sin(np.radians(42)), 0.16])
ARM_END_CM = 48.0  # beyond the wrist: further than any screen shows

BONES = (['upperarm01', 'upperarm02', 'lowerarm01', 'lowerarm02', 'wrist']
         + ['metacarpal%d' % i for i in range(1, 5)]
         + ['finger%d-%d' % (f, k) for f in range(1, 6) for k in (1, 2, 3)])
# Parts of the skin picture used: the arm's and the hand's (x0, y0, x1, y1).
ISLANDS = [(14, 210, 540, 569), (736, 1641, 1138, 2029)]
# The atlas is finer than the source, for the painted details: enough for the
# 18 pixels per centimetre at which the hand is drawn at most (src/hand.c).
ZOOM = 1.5
TINT = np.array([0.93, 0.80, 0.74])
UNIT = 400.0  # file units per centimetre


def unit(v):
    v = np.asarray(v, float)
    return v / np.linalg.norm(v)


def rodrigues(v):
    a = np.linalg.norm(v)
    if a < 1e-9:
        return np.eye(3)
    k = v / a
    K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
    return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


def between(a, b):
    """The smallest rotation that takes direction a to direction b."""
    a, b = unit(a), unit(b)
    v = np.cross(a, b)
    s = np.linalg.norm(v)
    if s < 1e-9:
        return np.eye(3)
    return rodrigues(v / s * np.arctan2(s, a @ b))


# ---- Sources ------------------------------------------------------------------

class RemoteFile(io.RawIOBase):
    """A file on a server, read by ranges: one picture out of a large zip."""

    def __init__(self, url):
        self.url, self.pos = url, 0
        head = urllib.request.Request(url, method='HEAD')
        with urllib.request.urlopen(head, timeout=60) as answer:
            self.size = int(answer.headers['Content-Length'])

    def seekable(self):
        return True

    def readable(self):
        return True

    def tell(self):
        return self.pos

    def seek(self, offset, whence=0):
        self.pos = offset + (0, self.pos, self.size)[whence]
        return self.pos

    def readinto(self, buffer):
        if self.pos >= self.size:
            return 0
        end = min(self.pos + len(buffer), self.size) - 1
        request = urllib.request.Request(
            self.url, headers={'Range': 'bytes=%d-%d' % (self.pos, end)})
        with urllib.request.urlopen(request, timeout=120) as answer:
            data = answer.read()
        buffer[:len(data)] = data
        self.pos += len(data)
        return len(data)


def fetch(cache):
    cache.mkdir(parents=True, exist_ok=True)
    for path in ('3dobjs/base.obj', 'rigs/standard/rig.default.json',
                 'rigs/standard/weights.default.json'):
        target = cache / Path(path).name
        if not target.exists():
            print('downloading', path)
            with urllib.request.urlopen(MPFB + path, timeout=120) as answer:
                target.write_bytes(answer.read())
    target = cache / Path(SKIN_NAME).name
    if not target.exists():
        print('downloading', SKIN_NAME)
        with zipfile.ZipFile(io.BufferedReader(RemoteFile(SKIN_ZIP), 1 << 16)) as z:
            target.write_bytes(z.read(SKIN_NAME))


class Arm:
    """The right arm and hand of the base mesh, at rest, with its skeleton."""

    def __init__(self, cache):
        verts, uvs, groups, group = [], [], {}, None
        for line in open(cache / 'base.obj'):
            p = line.split()
            if not p:
                continue
            if p[0] == 'v':
                verts.append([float(x) for x in p[1:4]])
            elif p[0] == 'vt':
                uvs.append([float(x) for x in p[1:3]])
            elif p[0] == 'g':
                group = p[1]
            elif p[0] == 'f':
                groups.setdefault(group, []).append(
                    [tuple(int(i) - 1 for i in c.split('/')[:2]) for c in p[1:]])
        verts = np.array(verts) * 10.0  # decimetres
        rig = json.load(open(cache / 'rig.default.json'))
        bones = rig.get('bones', rig)
        weights = json.load(open(cache / 'weights.default.json'))['weights']

        def joint(ref):
            if ref['strategy'] == 'CUBE':
                ids = sorted({v for f in groups[ref['cube_name']] for v, _ in f})
            elif ref['strategy'] == 'VERTEX':
                ids = [ref['vertex_index']]
            else:
                ids = ref['vertex_indices']
            return verts[ids].mean(0)

        self.head = {n: joint(bones[n + '.R']['head']) for n in BONES}
        self.tail = {n: joint(bones[n + '.R']['tail']) for n in BONES}
        table = np.zeros((len(verts), len(BONES)))
        for j, n in enumerate(BONES):
            for i, x in weights[n + '.R']:
                table[i, j] += x
        total = table.sum(1)
        faces = [f for f in groups['body'] if sum(total[v] > 0.5 for v, _ in f) >= 3]
        ids = sorted({v for f in faces for v, _ in f})
        remap = {v: i for i, v in enumerate(ids)}
        self.rest = verts[ids]
        self.weights = table[ids] / table[ids].sum(1, keepdims=True)
        self.quads = np.array([[remap[v] for v, _ in f] for f in faces])
        self.uv = np.array([[uvs[t] for _, t in f] for f in faces])
        self.bone = {n: i for i, n in enumerate(BONES)}
        self._smooth_wrist()

        # The hand at rest: towards the fingers, the thumb's side, the back.
        f = unit(self.head['finger3-1'] - self.head['wrist'])
        a = self.head['finger2-1'] - self.head['finger5-1']
        a = unit(a - f * (a @ f))
        self.fingers, self.thumbwards, self.back = f, a, np.cross(f, a)
        palm = -self.back
        self.pad = {1: unit(0.55 * palm - 0.85 * a), 2: palm, 3: palm, 4: palm, 5: palm}
        self.axes = {}
        for finger in range(1, 6):
            for k in (1, 2, 3):
                n = 'finger%d-%d' % (finger, k)
                d = unit(self.tail[n] - self.head[n])
                p = unit(self.pad[finger] - d * (self.pad[finger] @ d))
                # Flexion, abduction and twist.
                self.axes[n] = (unit(np.cross(d, p)), unit(np.cross(d, a)), d)

    def _neighbours(self, quads, count):
        near = [set() for _ in range(count)]
        for q in quads:
            for k in range(4):
                near[q[k]].add(int(q[(k + 1) % 4]))
                near[q[(k + 1) % 4]].add(int(q[k]))
        return [sorted(n) for n in near]

    def _smooth_wrist(self):
        """The wrist bends without pinching: blend the weights around it."""
        near = self._neighbours(self.quads, len(self.rest))
        around = np.where(np.linalg.norm(self.rest - self.head['wrist'], axis=1) < 6.0)[0]
        for _ in range(12):
            new = self.weights.copy()
            for i in around:
                new[i] = 0.4 * self.weights[i] + 0.6 * self.weights[near[i]].mean(0)
            self.weights = new

    def pose(self, angles):
        """The vertices with the hand in the given pose."""
        H = self.head
        hand_f = unit([-0.35, 0.93, -0.05])
        hand_a = unit([-0.62, 0.0, 0.78])
        hand_a = unit(hand_a - hand_f * (hand_a @ hand_f))
        at_rest = np.column_stack([self.thumbwards, self.fingers, self.back])
        aimed = np.column_stack([hand_a, hand_f, np.cross(hand_f, hand_a)])
        R = rodrigues(np.array([angles['rx'], angles['ry'], angles['rz']])) @ aimed @ at_rest.T
        wrist = np.array([angles['wx'], angles['wy'], angles['wz']])
        tr = {'wrist': (R, wrist - R @ H['wrist'])}
        direction = unit(FOREARM)
        fore = between(R @ (H['lowerarm01'] - H['wrist']), direction) @ R
        for n in ('lowerarm01', 'lowerarm02'):
            tr[n] = (fore, wrist - fore @ H['wrist'])
        # A straight elbow: the upper arm carries on.
        elbow = fore @ (H['lowerarm01'] - H['wrist']) + wrist
        upper = between(fore @ (H['upperarm01'] - H['lowerarm01']), direction) @ fore
        for n in ('upperarm01', 'upperarm02'):
            tr[n] = (upper, elbow - upper @ H['lowerarm01'])
        for i in range(1, 5):
            tr['metacarpal%d' % i] = tr['wrist']

        def turn(name, parent, flex, abduction=0.0, twist=0.0):
            a, b, d = self.axes[name]
            local = rodrigues(b * abduction) @ rodrigues(a * flex) @ rodrigues(d * twist)
            Rp, tp = tr[parent]
            tr[name] = (Rp @ local, Rp @ H[name] + tp - Rp @ local @ H[name])

        g = angles
        turn('finger1-1', 'wrist', g['t1f'], g['t1a'], g['t1t'])
        turn('finger1-2', 'finger1-1', g['t2f'], g['t2a'])
        turn('finger1-3', 'finger1-2', g['t3f'])
        for f in (2, 3, 4, 5):
            turn('finger%d-1' % f, 'metacarpal%d' % (f - 1), g['f%dm' % f], g['f%da' % f])
            turn('finger%d-2' % f, 'finger%d-1' % f, g['f%dp' % f])
            turn('finger%d-3' % f, 'finger%d-2' % f, g['f%dd' % f])
        out = np.zeros_like(self.rest)
        for n, i in self.bone.items():
            R_, t = tr[n]
            sel = self.weights[:, i] > 0
            out[sel] += self.weights[sel, i, None] * (self.rest[sel] @ R_.T + t)
        return out, wrist

class CatmullClark:
    """One level of subdivision of a quad mesh, as a reusable linear map."""

    def __init__(self, quads, count):
        edges, face_edges = {}, []
        for f in quads:
            face_edges.append([edges.setdefault(tuple(sorted((int(f[k]), int(f[(k + 1) % 4])))), len(edges))
                               for k in range(4)])
        self.edges = np.array(list(edges))
        self.quads_in = quads
        self.edge_faces = [[] for _ in edges]
        self.vertex_faces = [[] for _ in range(count)]
        self.vertex_edges = [[] for _ in range(count)]
        for i, (f, fe) in enumerate(zip(quads, face_edges)):
            for e in fe:
                self.edge_faces[e].append(i)
            for v in f:
                self.vertex_faces[v].append(i)
        for i, (a, b) in enumerate(self.edges):
            self.vertex_edges[a].append(i)
            self.vertex_edges[b].append(i)
        self.count = count
        ne = len(edges)
        self.quads = np.array([[quads[i][k], count + fe[k], count + ne + i, count + fe[(k - 1) % 4]]
                               for i, fe in enumerate(face_edges) for k in range(4)])

    def __call__(self, P):
        centres = P[self.quads_in].mean(1)
        mid = P[self.edges].mean(1)
        points = mid.copy()
        border = np.zeros(len(self.edges), bool)
        for i, fs in enumerate(self.edge_faces):
            if len(fs) == 2:
                points[i] = (mid[i] * 2 + centres[fs[0]] + centres[fs[1]]) / 4
            else:
                border[i] = True
        out = P.copy()
        for v in range(self.count):
            es = self.vertex_edges[v]
            b = [e for e in es if border[e]]
            if len(b) == 2:
                out[v] = 0.75 * P[v] + 0.125 * P[self.edges[b].sum(1) - v].sum(0)
            elif es and not b:
                n = len(es)
                out[v] = (centres[self.vertex_faces[v]].mean(0) + 2 * mid[es].mean(0) + (n - 3) * P[v]) / n
        return np.concatenate([out, points, centres])


def subdivide_uv(uv):
    out = []
    for f in uv:
        c = f.mean(0)
        for k in range(4):
            out.append([f[k], (f[k] + f[(k + 1) % 4]) / 2, c, (f[k] + f[(k - 1) % 4]) / 2])
    return np.array(out)


def normals(P, T):
    n = np.zeros_like(P)
    face = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for k in range(3):
        np.add.at(n, T[:, k], face)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def smooth(values, T, iterations):
    for _ in range(iterations):
        total = np.zeros_like(values)
        count = np.zeros(len(values))
        for a, b in ((0, 1), (1, 2), (2, 0)):
            np.add.at(total, T[:, a], values[T[:, b]])
            np.add.at(count, T[:, a], 1)
        values = 0.5 * values + 0.5 * total / np.maximum(count, 1)
    return values


# ---- Light --------------------------------------------------------------------

def ambient_light(P, T, N, directions=128, per_cm=6.0):
    """The share of the surrounding light that reaches each vertex."""
    n = 10
    bary = np.array([(i, j, n - i - j) for i in range(n + 1) for j in range(n + 1 - i)]) / n
    samples = np.einsum('sk,tkj->tsj', bary, P[T]).reshape(-1, 3)
    seen = np.zeros(len(P))
    total = np.zeros(len(P))
    for k in range(directions):  # spread evenly over the sphere
        z = 1.0 - 2.0 * (k + 0.5) / directions
        angle = k * np.pi * (3.0 - np.sqrt(5.0))
        d = np.array([np.sqrt(1 - z * z) * np.cos(angle), np.sqrt(1 - z * z) * np.sin(angle), z])
        u = unit(np.cross(d, [0.0, 0.0, 1.0]))
        basis = np.column_stack([u, np.cross(d, u)])
        flat = samples @ basis
        low = flat.min(0) - 1.0
        cells = ((flat - low) * per_cm).astype(int)
        width = cells[:, 0].max() + 3
        depth = np.full(width * (cells[:, 1].max() + 3), -1e9)
        np.maximum.at(depth, cells[:, 1] * width + cells[:, 0], samples @ d)
        at = ((P @ basis - low) * per_cm).astype(int)
        visible = P @ d >= depth[at[:, 1] * width + at[:, 0]] - 0.45
        # The table sends back less light than the room.
        weight = np.clip(N @ d, 0, None) * (1.0 if z > 0 else 0.35)
        seen += weight * visible
        total += weight
    return smooth(seen / np.maximum(total, 1e-9), T, 3)


# ---- Skin ---------------------------------------------------------------------

def noise(p):
    """Smooth value noise in [0, 1] of the points p (n x 3)."""
    base = np.floor(p).astype(np.int64)
    f = p - base
    f = f * f * (3 - 2 * f)
    out = 0.0
    for corner in range(8):
        d = np.array([corner & 1, corner >> 1 & 1, corner >> 2 & 1])
        c = base + d
        h = (c[:, 0] * 374761393 + c[:, 1] * 668265263 + c[:, 2] * 1274126177) & 0xffffffff
        h = ((h ^ (h >> 13)) * 1103515245) & 0xffffffff
        value = ((h ^ (h >> 16)) & 0xffff) / 65535.0
        out = out + value * np.prod(np.where(d, f, 1 - f), axis=1)
    return out


def bell(x, width):
    return np.exp(-(x / width) ** 2)


def nail_frame(arm, finger, p):
    """Where the points p are on the nail of a finger: along it from 0 (root)
    to 1 (tip), across it in half-widths, and how far towards its side."""
    n = 'finger%d-3' % finger
    start, end = arm.head[n], arm.tail[n]
    d = unit(end - start)
    up = unit(-arm.pad[finger] + d * (arm.pad[finger] @ d))
    side = np.cross(d, up)
    q = p - start
    length = np.linalg.norm(end - start)
    along = (q @ d / length - 0.50) / 0.50
    across = q @ side / (0.46 if finger == 1 else 0.34 if finger < 5 else 0.28)
    return along, across, q @ up


def nail_cover(along, across, above):
    """1 on the nail, 0 off it."""
    a = 2.0 * along - 1.0
    inside = 0.45 * a ** 4 + 0.55 * a ** 2 + across ** 2 * (0.9 + 0.1 * a)
    return np.clip((1.15 - inside) / 0.25, 0, 1) * np.clip(above / 0.15, 0, 1)


def paint(arm, colour, p, bone):
    """Creases, knuckles, nails and grain on the colours (n x 3, 0-255) of the
    skin at the points p of the arm at rest, each of the bone `bone`."""
    def mix(tone, t):
        t = np.clip(t, 0, 1)[:, None]
        return colour + (np.array(tone, float) - colour) * t

    colour = colour * TINT
    flush = (182.0, 98.0, 84.0)
    fold = (122.0, 66.0, 52.0)
    wobble = noise(p * 3.1) - 0.5

    # Blotches and grain, the same across the seams of the picture.
    blotch = noise(p * 0.9) * 0.65 + noise(p * 2.7 + 17.0) * 0.35
    colour = mix(flush, 0.42 * (blotch - 0.5))
    colour = mix((226.0, 180.0, 146.0), 0.36 * (0.5 - blotch))
    colour = colour * (1.0 + 0.085 * (noise(p * 9.0) - 0.5) + 0.075 * (noise(p * 19.0) - 0.5))[:, None]
    # Fine lines in two directions, the skin's weave.
    for turn, strength in ((0.6, 0.11), (-0.9, 0.08)):
        c, s = np.cos(turn), np.sin(turn)
        q = np.c_[c * p[:, 0] - s * p[:, 2], p[:, 1], s * p[:, 0] + c * p[:, 2]]
        ridge = noise(q * np.array([9.0, 3.0, 9.0]) + 5.0)
        colour = mix(fold, strength * bell(ridge - 0.5, 0.05))

    for finger in range(1, 6):
        mine = np.zeros(len(p), bool)
        for k in (1, 2, 3):
            mine |= bone == arm.bone['finger%d-%d' % (finger, k)]
        pad = arm.pad[finger]
        # The knuckle, at the root of the finger.
        root = arm.head['finger%d-1' % finger]
        d = np.linalg.norm(p - root - arm.back * 0.7, axis=1)
        colour = mix(flush, 0.30 * bell(d, 0.8))
        # The joints' creases: many on the back, one or two inside.
        for k in ((3,) if finger == 1 else (2, 3)):
            n = 'finger%d-%d' % (finger, k)
            joint = arm.head[n]
            d = unit(arm.tail[n] - arm.head['finger%d-%d' % (finger, k - 1)])
            q = p - joint
            u = q @ d + 0.09 * wobble
            radius = np.linalg.norm(q - (q @ d)[:, None] * d, axis=1)
            on = mine & (radius < 1.3) & (np.abs(u) < 0.9)
            top = np.clip(-(q @ pad) / np.maximum(radius, 1e-3) * 1.8 - 0.3, 0, 1) * on
            inner = np.clip((q @ pad) / np.maximum(radius, 1e-3) * 2.0 - 0.6, 0, 1) * on
            strength = 1.0 if k == 2 or finger == 1 else 0.7
            lines = (bell(u, 0.045) + 0.7 * bell(u - 0.17, 0.035) + 0.6 * bell(u + 0.15, 0.035)
                     + 0.35 * bell(u - 0.31, 0.03))
            broken = np.clip(noise(p * np.array([5.0, 5.0, 5.0]) + finger) * 2.2 - 0.3, 0, 1)
            colour = mix(flush, 0.34 * top * strength * bell(u, 0.42))
            colour = mix(fold, 0.34 * top * strength * lines * (0.45 + 0.55 * broken))
            colour = mix(fold, 0.30 * inner * (bell(u - 0.06, 0.05) + bell(u + 0.12, 0.045)))
        # The fingertip, then the nail.
        tip = arm.tail['finger%d-3' % finger]
        colour = mix(flush, 0.22 * bell(np.linalg.norm(p - tip, axis=1), 0.8) * mine)
        along, across, above = nail_frame(arm, finger, p)
        cover = nail_cover(along, across, above) * (bone == arm.bone['finger%d-3' % finger])
        nail = colour * 0.35 + np.array((196.0, 126.0, 114.0)) * 0.65
        nail += (np.array((216.0, 170.0, 148.0)) - nail) * np.clip((0.30 - along) * 3.5, 0, 1)[:, None]
        nail += (np.array((222.0, 196.0, 176.0)) - nail) * np.clip((along - 0.84) * 8.0, 0, 1)[:, None]
        nail *= (1.0 + 0.05 * (noise(np.c_[across * 9.0, along, across]) - 0.5))[:, None]
        a = 2.0 * along - 1.0
        around = (bell(np.sqrt(0.45 * a ** 4 + 0.55 * a ** 2 + across ** 2) - 1.12, 0.14)
                  * np.clip(above / 0.15, 0, 1) * (bone == arm.bone['finger%d-3' % finger])
                  * np.clip((0.8 - along) * 4.0, 0, 1))
        colour = mix(fold, 0.34 * around)
        colour = colour + (nail - colour) * cover[:, None]
    return np.clip(colour, 0, 255)


def bake(arm, source, rest, quads, uv, bone):
    """The atlas of the two parts of the skin picture, painted, and the place
    of each corner of the quads in it (texels)."""
    pictures = []
    for x0, y0, x1, y1 in ISLANDS:
        crop = source.crop((x0, y0, x1, y1))
        size = (round(crop.width * ZOOM), round(crop.height * ZOOM))
        pictures.append(crop.resize(size, Image.BICUBIC))
    atlas = Image.new('RGB', (sum(p.width for p in pictures), max(p.height for p in pictures)),
                      (212, 167, 137))
    offsets = [0, pictures[0].width]
    for picture, x in zip(pictures, offsets):
        atlas.paste(picture, (x, 0))

    texels = np.zeros(uv.shape)
    for i, face in enumerate(uv):
        px = face[:, 0] * source.width
        py = (1.0 - face[:, 1]) * source.height
        island = next(k for k, (x0, y0, x1, y1) in enumerate(ISLANDS)
                      if x0 <= px.mean() <= x1 and y0 <= py.mean() <= y1)
        x0, y0 = ISLANDS[island][:2]
        texels[i] = np.c_[(px - x0) * ZOOM + offsets[island], (py - y0) * ZOOM]

    w, h = atlas.size
    where = np.zeros((h, w, 3))
    owner = np.full((h, w), -1)
    T = np.vstack([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
    TUV = np.vstack([texels[:, [0, 1, 2]], texels[:, [0, 2, 3]]])
    for tri, p in zip(T, TUV):
        x0, y0 = np.maximum(np.floor(p.min(0)).astype(int) - 1, 0)
        x1, y1 = np.minimum(np.ceil(p.max(0)).astype(int) + 1, (w - 1, h - 1))
        d = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[2, 0] - p[0, 0]) * (p[1, 1] - p[0, 1])
        if abs(d) < 1e-9:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        w1 = ((xs - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[2, 0] - p[0, 0]) * (ys - p[0, 1])) / d
        w2 = ((p[1, 0] - p[0, 0]) * (ys - p[0, 1]) - (xs - p[0, 0]) * (p[1, 1] - p[0, 1])) / d
        w0 = 1 - w1 - w2
        inside = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
        point = (w0[..., None] * rest[tri[0]] + w1[..., None] * rest[tri[1]]
                 + w2[..., None] * rest[tri[2]])
        where[y0:y1 + 1, x0:x1 + 1][inside] = point[inside]
        owner[y0:y1 + 1, x0:x1 + 1][inside] = bone[tri[0]]

    colour = np.array(atlas, float)
    covered = owner >= 0
    painted = colour * TINT
    painted[covered] = paint(arm, colour[covered], where[covered], owner[covered])
    # Spread the painted edges a little past the seams.
    for _ in range(6):
        for axis, shift in ((0, 1), (0, -1), (1, 1), (1, -1)):
            grow = ~covered & np.roll(covered, shift, axis)
            painted[grow] = np.roll(painted, shift, axis)[grow]
            covered = covered | grow
    return Image.fromarray(np.clip(painted, 0, 255).astype(np.uint8)), texels


# ---- Writing ------------------------------------------------------------------

def screen(P):
    """To the file's axes: x right, y down the screen, z up."""
    return P * np.array([1.0, -1.0, 1.0])


def write(path, grip, opened, light, gloss, quads, texels):
    corners, index, triangles = [], {}, []
    for q, t in zip(quads, texels):
        ids = []
        for v, (u, w) in zip(q, t):
            key = (int(v), int(round(u * 16)), int(round(w * 16)))
            if key not in index:
                index[key] = len(corners)
                corners.append(key)
            ids.append(index[key])
        # Mirrored in y, so the winding is turned back.
        triangles += [(ids[0], ids[2], ids[1]), (ids[0], ids[3], ids[2])]
    assert max(len(grip), len(corners), len(triangles)) < 0xffff
    g = np.round(screen(grip) * UNIT).astype('<i2')
    o = np.round(screen(opened) * UNIT).astype('<i2') - g
    extra = np.c_[light, gloss]
    extra = np.round(np.clip(extra, 0, 1) * 255).astype(np.uint8)
    with open(path, 'wb') as out:
        out.write(b'DSSH' + struct.pack('<HHHH', 2, len(grip), len(corners), len(triangles)))
        for i in range(len(grip)):
            out.write(g[i].tobytes() + o[i].tobytes() + extra[i].tobytes())
        out.write(np.array(corners, '<u2').tobytes())
        out.write(np.array(triangles, '<u2').tobytes())
    print('%s: %d vertices, %d corners, %d triangles' % (path, len(grip), len(corners), len(triangles)))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--cache', type=Path, default=ROOT / 'build' / 'hand-model')
    parser.add_argument('--out', type=Path, default=ROOT / 'assets' / 'models')
    args = parser.parse_args()
    fetch(args.cache)
    arm = Arm(args.cache)

    grip, wrist = arm.pose(GRIP)
    opened, _ = arm.pose({k: v + OPEN.get(k, 0.0) for k, v in GRIP.items()})

    cc = CatmullClark(arm.quads, len(arm.rest))
    grip, opened, rest = cc(grip), cc(opened), cc(arm.rest)
    bone = cc(arm.weights).argmax(1)
    uv = subdivide_uv(arm.uv)
    quads = cc.quads

    # The far end of the arm is never on screen.
    far = (grip - wrist) @ unit(FOREARM)
    keep = far[quads].mean(1) < ARM_END_CM
    quads, uv = quads[keep], uv[keep]
    used = np.unique(quads)
    remap = np.full(len(grip), -1)
    remap[used] = np.arange(len(used))
    quads = remap[quads]
    grip, opened, rest, bone = grip[used], opened[used], rest[used], bone[used]
    for P in (grip, opened):
        P[:, 2] = np.maximum(P[:, 2], 0.1)  # nothing goes into the table

    T = np.vstack([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
    print('lighting...')
    light = ambient_light(grip, T, normals(grip, T))
    gloss = np.full(len(rest), 0.085 / 0.4)
    for finger in range(1, 6):
        cover = nail_cover(*nail_frame(arm, finger, rest)) * (bone == arm.bone['finger%d-3' % finger])
        gloss += cover * (0.20 / 0.4)

    print('painting...')
    source = Image.open(args.cache / Path(SKIN_NAME).name).convert('RGB')
    atlas, texels = bake(arm, source, rest, quads, uv, bone)
    args.out.mkdir(parents=True, exist_ok=True)
    atlas.save(args.out / 'hand_skin.jpg', quality=90)
    write(args.out / 'hand.bin', grip, opened, light, gloss, quads, texels)


if __name__ == '__main__':
    main()
