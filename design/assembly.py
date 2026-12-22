"""Perfboard assembly diagram for the scope front end -> design/assembly.svg.

Board: DigiKey DKS-SOLDERBREAD-02 (breadboard layout, three 3 mm mounting holes on the centre line). Each row's a-e holes are one strip,
f-j another; the four long rails are 3V3 / GND on each side. The script checks the layout
against the schematic netlist before drawing, so a wrong hole fails loudly.
Run: python design/assembly.py  (no dependencies)
"""
import math
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'assembly.svg')

# Grid x per column (units of 0.1"). Rails: L3/R3 = 3V3 (outer), LG/RG = GND (inner).
COLX = {'L3': 0, 'LG': 1, 'a': 3, 'b': 4, 'c': 5, 'd': 6, 'e': 7,
        'f': 10, 'g': 11, 'h': 12, 'i': 13, 'j': 14, 'RG': 16, 'R3': 17}
ROWS = range(1, 31)


def H(s):
    """'c15' -> ('c', 15); 'LG16' -> ('LG', 16)."""
    k = 2 if s[:2] in COLX else 1
    return s[:k], int(s[k:])


# ---------------------------------------------------------------- layout
# kind, ref, {pin: hole}, value, extra
PARTS = [
    # Power (left, top)
    ('J1', 'J1', {str(n): f"{'cd'[(n - 1) % 2]}{4 + (n - 1) // 2}" for n in range(1, 11)}, '2x5 power', {}),
    ('D', 'D1', {'A': 'a8', 'K': 'a12'}, '1N5819', {'glass': False}),
    ('U1', 'U1', {'1': 'c12', '2': 'c13', '3': 'c14'}, 'TSR 1-2450', {}),
    ('C', 'C1', {'1': 'e12', '2': 'e13'}, '10µ', {}),
    ('C', 'C2', {'1': 'a14', '2': 'LG14'}, '10µ', {}),
    # Channel 1 (left)
    ('R', 'R1', {'1': 'c16', '2': 'c19'}, '100k', {}),
    ('C', 'C3', {'1': 'a19', '2': 'a18'}, '560p', {}),
    ('R', 'R3', {'1': 'b19', '2': 'b18'}, '14.0k', {}),
    ('R', 'R5', {'1': 'd18', '2': 'd22'}, '1.00k', {}),
    ('R', 'R7', {'1': 'L320', '2': 'a20'}, '10.0k', {}),
    ('D', 'D3', {'A': 'c21', 'K': 'c22'}, 'BAT43', {'glass': True}),
    ('C', 'C6', {'1': 'a22', '2': 'LG22'}, '1n', {}),
    ('D', 'D2', {'A': 'b22', 'K': 'b23'}, 'BAT43', {'glass': True}),
    # Op-amp
    ('DIP', 'U2', {'1': 'e18', '2': 'e19', '3': 'e20', '4': 'e21',
                   '8': 'f18', '7': 'f19', '6': 'f20', '5': 'f21'}, 'MCP6002', {}),
    # Channel 2 + bias (right)
    ('R', 'R2', {'1': 'g16', '2': 'g20'}, '100k', {}),
    ('C', 'C8', {'1': 'i18', '2': 'i17'}, '100n', {}),
    ('R', 'R6', {'1': 'h19', '2': 'h23'}, '1.00k', {}),
    ('R', 'R4', {'1': 'i20', '2': 'i19'}, '14.0k', {}),
    ('C', 'C4', {'1': 'j20', '2': 'j19'}, '560p', {}),
    ('R', 'R8', {'1': 'i21', '2': 'i22'}, '7.32k', {}),
    ('C', 'C5', {'1': 'j21', '2': 'RG21'}, '10µ', {}),
    ('D', 'D5', {'A': 'g22', 'K': 'g23'}, 'BAT43', {'glass': True}),
    ('C', 'C7', {'1': 'j23', '2': 'RG23'}, '1n', {}),
    ('D', 'D4', {'A': 'i23', 'K': 'i24'}, 'BAT43', {'glass': True}),
]

# Insulated wire links on top of the board: (from, to, net colour key, optional via points)
LINKS = [
    ('a5', 'LG5', 'g'), ('a6', 'LG6', 'g'), ('a7', 'LG7', 'g'),   # J1 ground rows
    ('a13', 'LG13', 'g'),                                         # U1 GND
    ('a21', 'LG21', 'g'),                                         # U2 pin 4
    ('a23', 'L323', 'p'),                                         # CH1 clamp 3V3 row
    ('c20', 'g21', 'v', [(8.5, 20.5)]),                           # VB to pin 3, under the socket
    ('j17', 'RG17', 'g'), ('j18', 'R318', 'p'),                   # U2 decoupling, VDD
    ('j22', 'RG22', 'g'), ('j24', 'R324', 'p'),
    ('LG27', 'RG27', 'g'), ('L326', 'R326', 'p'),                 # tie the two sides' rails
]

# Off-board wires: (tag, hole, destination, colour key, tag position in grid units)
WIRES = [
    ('W1', 'e14', 'Board P2-1 (5V in)', 'f', (9.4, 13.4)),
    ('W2', 'L316', 'Board P4-1 (3V3 out)', 'p', (-2.6, 16.0)),
    ('W3', 'LG16', 'Board P2-2 (GND)', 'g', (-2.6, 17.2)),
    ('W4', 'e22', 'Board P3-1 (GPIO2, CH1)', 's', (8.5, 23.2)),
    ('W5', 'f23', 'Board P3-2 (GPIO3, CH2)', 's', (8.5, 24.4)),
    ('W6', 'a16', 'J3 tip (IN 1)', 's', (-2.6, 13.4)),
    ('W7', 'LG15', 'J3 sleeve', 'g', (-2.6, 14.6)),
    ('W8', 'h16', 'J4 tip (IN 2)', 's', (19.6, 13.2)),
    ('W9', 'RG16', 'J4 sleeve', 'g', (19.6, 14.4)),
]

# Netlist from the schematic.
NETS = {
    '-12V': ['J1.1', 'J1.2'],
    'GND': [f'J1.{n}' for n in range(3, 9)] + ['U1.2', 'C1.2', 'C2.2', 'C5.2', 'C6.2', 'C7.2', 'C8.2',
                                               'R8.2', 'D3.A', 'D5.A', 'U2.4', 'W3', 'W7', 'W9'],
    '+12V': ['J1.9', 'J1.10', 'D1.A'],
    '+12V_PROT': ['D1.K', 'C1.1', 'U1.1'],
    '+5V': ['U1.3', 'C2.1', 'W1'],
    '+3V3': ['R7.1', 'U2.8', 'C8.1', 'D2.K', 'D4.K', 'W2'],
    'VB': ['R7.2', 'R8.1', 'C5.1', 'U2.3', 'U2.5'],
    'IN1': ['W6', 'R1.1'], 'IN1-': ['R1.2', 'R3.1', 'C3.1', 'U2.2'],
    'OUT1': ['R3.2', 'C3.2', 'R5.1', 'U2.1'], 'ADC1': ['R5.2', 'C6.1', 'D2.A', 'D3.K', 'W4'],
    'IN2': ['W8', 'R2.1'], 'IN2-': ['R2.2', 'R4.1', 'C4.1', 'U2.6'],
    'OUT2': ['R4.2', 'C4.2', 'R6.1', 'U2.7'], 'ADC2': ['R6.2', 'C7.1', 'D4.A', 'D5.K', 'W5'],
}

# Areas a part's body covers (grid units), whose other holes must stay empty.
BODY = {'J1': (5.5, 6.0, 1.74, 4.0),    # shrouded 2x5: 8.9 x 20.3 mm, centred on its pins
        'U1': (5.0, 13.0, 1.48, 2.3),   # TSR 1: 11.7 x 7.5 mm, assumed centred on its pins
        'U2': (8.5, 19.5, 1.05, 2.05)}  # DIP-8 socket

# Mounting holes (grid units): 3 mm, on the centre line, 71.1 mm (28 x 0.1") between the outer two.
MOUNT = [(8.5, 1.5), (8.5, 15.5), (8.5, 29.5)]
HOLE_R = 1.5 / 2.54
KEEPOUT = 3.3 / 2.54  # M3 nut or hex standoff is 6.35 mm across corners, plus margin
LEAD_HW = 0.45        # half-width of a lying part's body or a link, grid units


def seg_dist(p, a, b):
    """Distance from point p to segment a-b."""
    (px, py), (ax, ay), (bx, by) = p, a, b
    dx, dy = bx - ax, by - ay
    t = 0 if dx == dy == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


# ---------------------------------------------------------------- check
def check():
    holes = {(c, r) for c in COLX for r in ROWS}
    parent = {h: h for h in holes}

    def find(h):
        while parent[h] != h:
            parent[h] = parent[parent[h]]
            h = parent[h]
        return h

    def union(a, b):
        parent[find(a)] = find(b)

    for r in ROWS:  # strips and rails
        for side in ('abcde', 'fghij'):
            for c in side[1:]:
                union((side[0], r), (c, r))
        for c in ('L3', 'LG', 'RG', 'R3'):
            if r > 1:
                union((c, 1), (c, r))
    for f, t, *_ in LINKS:
        union(H(f), H(t))

    pins, used = {}, {}
    for _, ref, pmap, *_ in PARTS:
        for p, h in pmap.items():
            pins[f'{ref}.{p}'] = H(h)
    for tag, h, *_ in WIRES:
        pins[tag] = H(h)
    for name, h in list(pins.items()) + [(f'link {f}', H(f)) for f, *_ in LINKS] + \
            [(f'link {t}', H(t)) for _, t, *_ in LINKS]:
        assert h in holes, f'{name}: no hole {h}'
        assert h not in used, f'{name} and {used[h]} share hole {h}'
        used[h] = name

    roots = {}
    for net, members in NETS.items():
        rs = {find(pins[m]) for m in members}
        assert len(rs) == 1, f'net {net} is split: ' + ', '.join(f'{m}@{pins[m]}' for m in members)
        r = rs.pop()
        assert r not in roots, f'nets {net} and {roots[r]} are shorted'
        roots[r] = net
    listed = {m for ms in NETS.values() for m in ms}
    assert listed == set(pins), f'pins not in netlist: {set(pins) ^ listed}'

    def covered_by(a, b):  # holes strictly between two pins of a straight lead
        (ca, ra), (cb, rb) = a, b
        xa, xb = COLX[ca], COLX[cb]
        out = []
        for (c, r) in holes:
            x = COLX[c]
            if (c, r) in (a, b):
                continue
            if (xb - xa) * (r - ra) == (rb - ra) * (x - xa) and min(xa, xb) <= x <= max(xa, xb) \
                    and min(ra, rb) <= r <= max(ra, rb):
                out.append((c, r))
        return out

    for kind, ref, pmap, *_ in PARTS:
        hs = [H(h) for h in pmap.values()]
        if kind in ('R', 'D', 'C') :
            for h in covered_by(*hs):
                assert h not in used, f'{ref} body lies over {used[h]} at {h}'
        if ref in BODY:
            cx, cy, hw, hh = BODY[ref]
            for h in holes:
                if h in used and h not in hs and abs(COLX[h[0]] - cx) < hw and abs(h[1] - cy) < hh:
                    raise AssertionError(f'{ref} body covers {used[h]} at {h}')

    # mounting hole keep-out: nothing on the board may come within KEEPOUT of a hole centre
    gxy = lambda h: (COLX[h[0]], h[1])
    for m in MOUNT:
        for ref, (cx, cy, hw, hh) in BODY.items():
            dx, dy = max(abs(m[0] - cx) - hw, 0), max(abs(m[1] - cy) - hh, 0)
            assert math.hypot(dx, dy) >= KEEPOUT, f'{ref} body is inside the keep-out of mounting hole {m}'
        for kind, ref, pmap, *_ in PARTS:
            if kind in ('R', 'D', 'C'):
                a, b = (gxy(H(h)) for h in pmap.values())
                assert seg_dist(m, a, b) >= KEEPOUT + LEAD_HW, f'{ref} is inside the keep-out of mounting hole {m}'
        for f, t, _, *via in LINKS:
            pts = [gxy(H(f))] + list(via[0] if via else ()) + [gxy(H(t))]
            for a, b in zip(pts, pts[1:]):
                assert seg_dist(m, a, b) >= KEEPOUT + LEAD_HW, f'link {f}-{t} crosses mounting hole {m}'
        for h, name in used.items():
            assert math.hypot(*(u - v for u, v in zip(gxy(h), m))) >= KEEPOUT, f'{name} is in the keep-out of {m}'
    return len(pins)


# ---------------------------------------------------------------- draw
P = 30                    # px per 0.1"
OX, OY = 120, 100          # px of grid (0, 0)
W_SVG, H_SVG = 1360, 1680
INK, NOTE = '#222', '#666'
NETC = {'g': '#2b5fb4', 'p': '#d03a2e', 'v': '#7a3fb0', 's': '#1f8a5b', 'f': '#e07b00'}
BAND = ['#000', '#7b4a1e', '#d32', '#f80', '#fd0', '#3a3', '#36c', '#83c', '#888', '#fff']
BANDS = {'100k': [1, 0, 0, 3, 1], '14.0k': [1, 4, 0, 2, 1], '1.00k': [1, 0, 0, 1, 1],
         '10.0k': [1, 0, 0, 2, 1], '7.32k': [7, 3, 2, 1, 1]}

svg = []


def xy(h):
    c, r = H(h) if isinstance(h, str) else h
    return OX + COLX[c] * P, OY + r * P


def g(x, y):
    return OX + x * P, OY + y * P


def text(x, y, s, size=11, color=INK, anchor='middle', weight='normal', rot=0, halo=False):
    tr = f' transform="rotate({rot} {x:.1f} {y:.1f})"' if rot else ''
    hl = ' paint-order="stroke" stroke="#fff" stroke-width="3.5" stroke-linejoin="round"' if halo else ''
    svg.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{color}" text-anchor="{anchor}" '
               f'font-weight="{weight}" dominant-baseline="middle"{tr}{hl}>{s}</text>')


def line(p, q, color='#8a8a8a', w=2.0, extra=''):
    svg.append(f'<line x1="{p[0]:.1f}" y1="{p[1]:.1f}" x2="{q[0]:.1f}" y2="{q[1]:.1f}" stroke="{color}" '
               f'stroke-width="{w}" stroke-linecap="round"{extra}/>')


def body_group(p, q, draw):
    """Run draw() in a frame centred between p and q, x along p->q."""
    import math
    mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
    ang = math.degrees(math.atan2(q[1] - p[1], q[0] - p[0]))
    span = math.hypot(q[0] - p[0], q[1] - p[1])
    svg.append(f'<g transform="translate({mx:.1f} {my:.1f}) rotate({ang:.1f})">')
    draw(span)
    svg.append('</g>')


# Reference label position, grid units from the part's midpoint (values are in the side table).
LBL = {'R4': (-0.62, -0.8)}


def label_for(p, q, s, sub=None, side=1):
    mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
    if s in LBL:
        dx, dy = LBL[s]
    elif abs(q[0] - p[0]) < abs(q[1] - p[1]):  # vertical part: beside it
        dx, dy = side * 0.75, 0
    else:
        dx, dy = 0, -0.62
    text(mx + dx * P, my + dy * P, s, 12, INK, 'middle', 'bold', halo=True)


def draw_resistor(ref, p, q, val, side):
    span = abs((q[0] - p[0]) + (q[1] - p[1])) / P
    line(p, q)
    if span >= 2:  # lying flat
        def d(s):
            L, Wd = min(2.5 * P, s - 0.8 * P), 0.78 * P
            svg.append(f'<rect x="{-L / 2:.1f}" y="{-Wd / 2:.1f}" width="{L:.1f}" height="{Wd:.1f}" rx="{Wd / 2:.1f}" '
                       f'fill="#9cc3e6" stroke="#4a6f94" stroke-width="1"/>')
            for k, b in enumerate(BANDS[val]):
                bx = -L / 2 + L * (0.2 + 0.13 * k) + (0.12 * L if k == 4 else 0)
                svg.append(f'<rect x="{bx:.1f}" y="{-Wd / 2:.1f}" width="{0.07 * L:.1f}" height="{Wd:.1f}" '
                           f'fill="{BAND[b]}"/>')
        body_group(p, q, d)
    else:  # standing: body on pin 1, lead loops over to pin 2
        svg.append(f'<circle cx="{p[0]:.1f}" cy="{p[1]:.1f}" r="{0.46 * P:.1f}" fill="#9cc3e6" stroke="#4a6f94"/>')
        svg.append(f'<circle cx="{p[0]:.1f}" cy="{p[1]:.1f}" r="{0.30 * P:.1f}" fill="none" '
                   f'stroke="{BAND[BANDS[val][1]]}" stroke-width="2.5"/>')
    label_for(p, q, ref, val, side)


def draw_cap(ref, p, q, val, side):
    line(p, q)

    def d(s):
        rx = max(0.62 * P, min(s / 2, 0.9 * P))
        svg.append(f'<ellipse cx="0" cy="0" rx="{rx:.1f}" ry="{0.40 * P:.1f}" fill="#e9b04a" stroke="#a7761f"/>')
    body_group(p, q, d)
    label_for(p, q, ref, val, side)


def draw_diode(ref, a, k, val, glass, side):
    line(a, k)

    def d(s):
        L = min(2.0 * P if not glass else 1.5 * P, s - 0.6 * P) if s > P * 1.5 else 0.95 * P
        Wd = (0.9 if not glass else 0.62) * P
        fill, band = ('#2a2a2a', '#cfcfcf') if not glass else ('#e98b4f', '#111')
        svg.append(f'<rect x="{-L / 2:.1f}" y="{-Wd / 2:.1f}" width="{L:.1f}" height="{Wd:.1f}" rx="3" '
                   f'fill="{fill}" stroke="#333" stroke-width="0.8"/>')
        svg.append(f'<rect x="{L / 2 - 0.22 * L:.1f}" y="{-Wd / 2:.1f}" width="{0.14 * L:.1f}" height="{Wd:.1f}" '
                   f'fill="{band}"/>')
    body_group(a, k, d)
    label_for(a, k, ref, val, side)


def draw_link(f, t, key, via=()):
    pts = [xy(f)] + [g(*v) for v in via] + [xy(t)]
    path = 'M' + ' L'.join(f'{x:.1f} {y:.1f}' for x, y in pts)
    svg.append(f'<path d="{path}" fill="none" stroke="#fff" stroke-width="6.5" stroke-linecap="round" '
               f'stroke-linejoin="round"/>')
    svg.append(f'<path d="{path}" fill="none" stroke="{NETC[key]}" stroke-width="4" stroke-linecap="round" '
               f'stroke-linejoin="round"/>')
    for x, y in (pts[0], pts[-1]):
        svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="3.2" fill="#c9c9c9" stroke="#555" stroke-width="0.8"/>')


def draw_wire(tag, h, key, pos):
    p, q = xy(h), g(*pos)
    line(p, q, NETC[key], 2.2, ' stroke-dasharray="4 3"')
    svg.append(f'<circle cx="{p[0]:.1f}" cy="{p[1]:.1f}" r="6" fill="none" stroke="{NETC[key]}" stroke-width="2.4"/>')
    svg.append(f'<rect x="{q[0] - 15:.1f}" y="{q[1] - 9:.1f}" width="30" height="18" rx="9" fill="{NETC[key]}"/>')
    text(q[0], q[1] + 0.5, tag, 11, '#fff', 'middle', 'bold')


def draw():
    svg.append(f'<rect width="{W_SVG}" height="{H_SVG}" fill="#fff"/>')
    text(24, 30, 'Eurorack scope: perfboard assembly (component side)', 19, INK, 'start', 'bold')
    text(24, 54, 'Board: DigiKey DKS-SOLDERBREAD-02 (PB1), 81.3 x 50.8 mm. Rev 0.3, matches schematic.svg and '
                 'BOM.md. Hole positions and mounting-hole clearance verified by assembly.py.', 11, NOTE, 'start')

    # board: 81.3 x 50.8 mm = 32 x 20 grid units, centred on the hole grid, with half-hole edge notches
    x0, y0 = g(-1.5, -0.5)
    x1, y1 = g(18.5, 31.5)
    svg.append(f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="12" fill="#f3efe2" '
               f'stroke="#b9b096" stroke-width="2"/>')
    notches = [(-1.5, 1.5), (-1.5, 29.5), (18.5, 2), (18.5, 29), (2, -0.5), (15, -0.5), (2, 31.5), (15, 31.5)]
    for nx, ny in notches:
        c = g(nx, ny)
        svg.append(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{HOLE_R * P:.1f}" fill="#fff" stroke="#b9b096" '
                   f'stroke-width="2"/>')
    # rails
    for c, col in (('L3', NETC['p']), ('LG', NETC['g']), ('RG', NETC['g']), ('R3', NETC['p'])):
        x = OX + COLX[c] * P
        svg.append(f'<rect x="{x - 0.32 * P:.1f}" y="{OY + 0.6 * P:.1f}" width="{0.64 * P:.1f}" '
                   f'height="{29.8 * P:.1f}" rx="6" fill="{col}" fill-opacity="0.16"/>')
        text(x, OY + 0.05 * P, '3V3' if c[1] == '3' else 'GND', 10, col, 'middle', 'bold')
    # strips
    for r in ROWS:
        for a, b in (('a', 'e'), ('f', 'j')):
            xa, xb = OX + COLX[a] * P, OX + COLX[b] * P
            svg.append(f'<rect x="{xa - 0.36 * P:.1f}" y="{OY + r * P - 0.30 * P:.1f}" width="{xb - xa + 0.72 * P:.1f}" '
                       f'height="{0.60 * P:.1f}" rx="6" fill="#e6d3ab" fill-opacity="0.65"/>')
        text(OX + 2.0 * P, OY + r * P, str(r), 8.5, '#9a927a')
        text(OX + 15.0 * P, OY + r * P, str(r), 8.5, '#9a927a')
    for c in 'abcdefghij':
        text(OX + COLX[c] * P, OY + 0.05 * P, c, 10, '#9a927a')
        text(OX + COLX[c] * P, OY + 30.75 * P, c, 10, '#9a927a')
    for c in COLX:
        for r in ROWS:
            x, y = OX + COLX[c] * P, OY + r * P
            svg.append(f'<circle cx="{x}" cy="{y}" r="4.6" fill="#d8b36a"/><circle cx="{x}" cy="{y}" r="2.1" fill="#5b5444"/>')

    # links first (the VB link runs under U2), parts on top
    for f, t, key, *via in LINKS:
        draw_link(f, t, key, via[0] if via else ())

    # J1 shrouded header
    cx, cy, hw, hh = BODY['J1']
    a, b = g(cx - hw, cy - hh), g(cx + hw, cy + hh)
    svg.append(f'<rect x="{a[0]:.1f}" y="{a[1]:.1f}" width="{b[0] - a[0]:.1f}" height="{b[1] - a[1]:.1f}" rx="3" '
               f'fill="#3a3a3a" fill-opacity="0.88" stroke="#111"/>')
    k = g(cx + hw, cy)  # keying slot on the outer side
    svg.append(f'<rect x="{k[0] - 5:.1f}" y="{k[1] - 0.9 * P:.1f}" width="5" height="{1.8 * P:.1f}" fill="#f3efe2"/>')
    for n in range(1, 11):
        x, y = xy(f"{'cd'[(n - 1) % 2]}{4 + (n - 1) // 2}")
        svg.append(f'<rect x="{x - 3.5:.1f}" y="{y - 3.5:.1f}" width="7" height="7" fill="#d4af37"/>')
    p1 = xy('c4')
    svg.append(f'<rect x="{p1[0] - 0.42 * P:.1f}" y="{p1[1] - 0.42 * P:.1f}" width="{1.84 * P:.1f}" '
               f'height="{0.84 * P:.1f}" fill="none" stroke="#e33" stroke-width="2.4"/>')
    for r, s_, col in ((4, '−12V', '#ff8a80'), (6, 'GND', '#9cc3ff'), (8, '+12V', '#ff8a80')):
        text(g(4.25, 0)[0], g(0, r)[1], s_, 9, col, 'middle', 'bold')
    text(b[0] + 8, g(0, 4.4)[1], 'J1', 12, INK, 'start', 'bold')
    text(b[0] + 8, g(0, 5.3)[1], 'eurorack power', 10, NOTE, 'start')
    text(b[0] + 8, g(0, 6.1)[1], 'red stripe = row 4', 10, '#e33', 'start')

    # U1 buck module
    cx, cy, hw, hh = BODY['U1']
    a, b = g(cx - hw, cy - hh), g(cx + hw, cy + hh)
    svg.append(f'<rect x="{a[0]:.1f}" y="{a[1]:.1f}" width="{b[0] - a[0]:.1f}" height="{b[1] - a[1]:.1f}" rx="4" '
               f'fill="#1d1d1d" fill-opacity="0.85" stroke="#000"/>')
    for n, h in (('1 Vin', 'c12'), ('2 GND', 'c13'), ('3 5V', 'c14')):
        x, y = xy(h)
        svg.append(f'<rect x="{x - 3:.1f}" y="{y - 3:.1f}" width="6" height="6" fill="#d4af37"/>')
        text(x + 9, y, n, 9, '#ddd', 'start')
    text(b[0] + 8, g(0, 11.0)[1], 'U1  TSR 1-2450', 11, INK, 'start', 'bold')

    # U2 DIP-8 in socket
    a, b = g(7.45, 17.45), g(9.55, 21.55)
    svg.append(f'<rect x="{a[0]:.1f}" y="{a[1]:.1f}" width="{b[0] - a[0]:.1f}" height="{b[1] - a[1]:.1f}" rx="3" '
               f'fill="#2c2c2c" stroke="#000"/>')
    n0 = g(8.5, 17.45)
    svg.append(f'<path d="M{n0[0] - 6:.1f} {n0[1]:.1f} a6 6 0 0 0 12 0" fill="#f3efe2"/>')
    d1 = g(7.85, 17.95)
    svg.append(f'<circle cx="{d1[0]:.1f}" cy="{d1[1]:.1f}" r="2.6" fill="#ddd"/>')
    for n, h in (('1', 'e18'), ('2', 'e19'), ('3', 'e20'), ('4', 'e21'),
                 ('8', 'f18'), ('7', 'f19'), ('6', 'f20'), ('5', 'f21')):
        x, y = xy(h)
        svg.append(f'<rect x="{x - 3.5:.1f}" y="{y - 3.5:.1f}" width="7" height="7" fill="#c9c9c9"/>')
        text(x + (10 if n in '1234' else -10), y, n, 9, '#ddd')
    mid = g(8.5, 19.5)
    text(mid[0], mid[1] - 7, 'U2', 11, '#fff', 'middle', 'bold', rot=-90)
    text(mid[0] + 7, mid[1] - 7, 'MCP6002', 8, '#ccc', 'middle', rot=-90)


    side = {'R7': -1, 'C3': -1, 'R3': -1, 'C1': 1, 'C2': -1, 'C6': -1, 'D2': -1, 'D1': -1,
            'R1': 1, 'R5': 1, 'D3': 1, 'R2': -1, 'R6': -1, 'R4': 1, 'C4': 1, 'R8': 1, 'C5': 1,
            'D5': -1, 'C7': 1, 'D4': 1, 'C8': 1}
    for kind, ref, pmap, val, extra in PARTS:
        hs = [xy(h) for h in pmap.values()]
        s = side.get(ref, 1)
        if kind == 'R':
            draw_resistor(ref, hs[0], hs[1], val, s)
        elif kind == 'C':
            draw_cap(ref, hs[0], hs[1], val, s)
        elif kind == 'D':
            draw_diode(ref, xy(pmap['A']), xy(pmap['K']), val, extra['glass'], s)

    for tag, h, dest, key, pos in WIRES:
        draw_wire(tag, h, key, pos)

    # mounting holes, keep-out, and the spacing dimension right of the board
    dimx = g(20.9, 0)[0]
    for k, (mx, my) in enumerate(MOUNT):
        c = g(mx, my)
        svg.append(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{KEEPOUT * P:.1f}" fill="#fff" fill-opacity="0.55" '
                   f'stroke="#c0392b" stroke-width="1.6" stroke-dasharray="5 4"/>')
        svg.append(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{HOLE_R * P:.1f}" fill="#fff" stroke="#555" '
                   f'stroke-width="2"/>')
        text(c[0], c[1], f'H{k + 1}', 10, '#555', 'middle', 'bold')
        line(g(18.6, my), (dimx + 6, c[1]), '#c0392b', 1, ' stroke-dasharray="2 3"')
    for (_, ya), (_, yb) in zip(MOUNT, MOUNT[1:]):
        a, b = g(20.9, ya), g(20.9, yb)
        line(a, b, '#c0392b', 1.4)
        for y in (a[1], b[1]):
            line((dimx - 5, y), (dimx + 5, y), '#c0392b', 1.4)
        mid = (a[1] + b[1]) / 2
        text(dimx + 12, mid, '35.56 mm', 10, '#c0392b', 'middle', rot=-90)
    text(g(18.5, 0)[0], g(0, 32.3)[1], 'H1–H3: 71.12 mm (28 x 0.1") between H1 and H3', 10, '#c0392b', 'end')

    legend()
    draw_back(70, 1260)
    svg.insert(0, f'<svg xmlns="http://www.w3.org/2000/svg" width="{W_SVG}" height="{H_SVG}" '
                  f'viewBox="0 0 {W_SVG} {H_SVG}" font-family="Arial, Helvetica, sans-serif">')
    svg.append('</svg>')


# ES3C40P back view (data pack ES3C40P_Size.pdf "Back" + spec Fig. 4.1), mm from the top-left corner.
# Connector centres along the edges: top 49.46 / 70.62 / 90.57, bottom 30.12 / 56.18.
BACK_W, BACK_H = 112.21, 61.04
# Pins are listed left to right as seen from the back, from the silkscreen labels in the spec's back photo
# (P2 sits on the opposite edge, rotated 180 degrees, so its order runs the other way).
BACK_CONN = [  # name, label, x, y (housing centre), pins: (pin, name, wire tag or None)
    ('SPEAKER', 'speaker', 49.46, 3.2, [(1, '', None), (2, '', None)]),
    ('P4', 'I2C', 70.62, 3.2, [(4, 'SDA', None), (3, 'SCL', None), (2, 'GND', None), (1, '3V3', 'W2')]),
    ('P3', 'expand IO', 90.57, 3.2, [(4, 'IO21', None), (3, 'IO14', None), (2, 'IO3', 'W5'), (1, 'IO2', 'W4')]),
    ('BAT', 'battery', 30.12, BACK_H - 3.2, [(1, '', None), (2, '', None)]),
    ('P2', 'UART', 56.18, BACK_H - 3.2, [(1, '5V', 'W1'), (2, 'GND', 'W3'), (3, 'TXD', None), (4, 'RXD', None)]),
]


def draw_back(ox, oy, S=4.6):
    """Back of the display board to scale, with enlarged pin-outs of the sockets W1-W5 plug into."""
    m = lambda x, y: (ox + x * S, oy + y * S)
    text(24, oy - 150, 'Display board (ES3C40P), back view: sockets for W1–W5', 15, INK, 'start', 'bold')
    text(24, oy - 130, 'Board and socket positions to scale from the data pack outline drawing; pin-outs enlarged, in their real '
                       'left-to-right order seen from the back. Wire by the silkscreen names; pin numbers are inferred.',
         11, NOTE, 'start')
    a, b = m(0, 0), m(BACK_W, BACK_H)
    svg.append(f'<rect x="{a[0]:.1f}" y="{a[1]:.1f}" width="{b[0] - a[0]:.1f}" height="{b[1] - a[1]:.1f}" '
               f'rx="{3.5 * S:.1f}" fill="#1f2a24" stroke="#000" stroke-width="1.5"/>')
    for hx, hy in ((4, 4), (BACK_W - 4, 4), (4, BACK_H - 4), (BACK_W - 4, BACK_H - 4)):
        c = m(hx, hy)
        svg.append(f'<circle cx="{c[0]:.1f}" cy="{c[1]:.1f}" r="{1.6 * S:.1f}" fill="#fff" stroke="#bbb"/>')
    c = m(0, BACK_H / 2)
    svg.append(f'<rect x="{c[0] - 2 * S:.1f}" y="{c[1] - 4.5 * S:.1f}" width="{7.5 * S:.1f}" height="{9 * S:.1f}" '
               f'rx="5" fill="#b9b9b9" stroke="#666"/>')
    text(c[0] + 9 * S, c[1], 'USB-C', 11, '#ddd', 'start')
    text(*m(BACK_W / 2, BACK_H / 2), 'back of display PCB', 12, '#7f8c84')
    callout_x = {'P4': m(BACK_W, 0)[0] - 330, 'P3': m(BACK_W, 0)[0] - 120, 'P2': m(56.18, 0)[0]}
    for ref, label, x, y, pins in BACK_CONN:
        top = y < BACK_H / 2
        n, pitch = len(pins), 1.25
        hw = (n - 1) * pitch / 2 + 1.6
        used = ref in callout_x
        p0, p1 = m(x - hw, y - 2.2), m(x + hw, y + 2.2)
        svg.append(f'<rect x="{p0[0]:.1f}" y="{p0[1]:.1f}" width="{p1[0] - p0[0]:.1f}" height="{p1[1] - p0[1]:.1f}" '
                   f'rx="2" fill="{"#f4f1e6" if used else "#8d8d8d"}" stroke="{"#e07b00" if used else "#555"}" '
                   f'stroke-width="{2.2 if used else 1}"/>')
        text(*m(x, y + (5.2 if top else -5.2)), f'{ref} {label}' if used else label, 11 if used else 10,
             '#fff' if used else '#aaa', 'middle', 'bold' if used else 'normal')
        if not used:
            continue
        # enlarged pin-out box above (top sockets) or below (bottom socket) the board
        PW, BH = 46, 92
        cx = callout_x[ref]
        bx, by = cx - n * PW / 2, (oy - BH - 22) if top else (b[1] + 22)
        anchor = (p0[1] if top else p1[1])
        line((m(x, 0)[0], anchor), (cx, by + BH if top else by), '#e07b00', 1.5)
        svg.append(f'<rect x="{bx:.1f}" y="{by:.1f}" width="{n * PW}" height="{BH}" rx="6" fill="#fff" '
                   f'stroke="#e07b00" stroke-width="1.5"/>')
        text(cx, by + 12, f'{ref}  {label}  (1.25 mm, 4-pin)', 11, INK, 'middle', 'bold')
        for k, (pn, name, tag) in enumerate(pins):
            px = bx + PW / 2 + k * PW
            svg.append(f'<rect x="{px - 6:.1f}" y="{by + 24:.1f}" width="12" height="12" fill="#d4af37" '
                       f'stroke="#8a6d1c"/>')
            text(px, by + 46, str(pn), 10, NOTE)
            text(px, by + 59, name, 11, INK if tag else NOTE, 'middle', 'bold' if tag else 'normal')
            if tag:
                key = next(k_ for t, _, _, k_, _ in WIRES if t == tag)
                svg.append(f'<rect x="{px - 15:.1f}" y="{by + 68:.1f}" width="30" height="18" rx="9" '
                           f'fill="{NETC[key]}"/>')
                text(px, by + 77.5, tag, 11, '#fff', 'middle', 'bold')

    # pin table, so the back view reads without the legend
    tx, ty = m(BACK_W, 0)[0] + 50, oy + 4
    text(tx, ty, 'Socket pins used', 13, INK, 'start', 'bold')
    ty += 22
    for tag, h, dest, key, _ in WIRES[:5]:
        svg.append(f'<rect x="{tx}" y="{ty - 8}" width="26" height="16" rx="8" fill="{NETC[key]}"/>')
        text(tx + 13, ty + 0.5, tag, 10, '#fff', 'middle', 'bold')
        text(tx + 34, ty, dest, 11, INK, 'start')
        text(tx + 220, ty, f'perfboard {h}', 11, NOTE, 'start')
        ty += 20
    ty += 6
    for s_ in ('Leads: one 1.25 mm → Dupont lead comes with the board; W11 cut in half gives the other two.',
               'P2 is the UART socket: power goes in on its 5V and GND pins.',
               'USB-C can stay plugged in while rack-powered: the board’s D8 blocks back-feed.'):
        text(tx, ty, s_, 11, NOTE, 'start')
        ty += 17


def legend():
    x, y = 780, 100

    def h2(s):
        nonlocal y
        text(x, y, s, 13, INK, 'start', 'bold')
        y += 20

    def row(s, color=INK, size=11, dy=17):
        nonlocal y
        text(x, y, s, size, color, 'start')
        y += dy

    h2('Off-board wires')
    for tag, h, dest, key, _ in WIRES:
        svg.append(f'<rect x="{x}" y="{y - 8}" width="26" height="16" rx="8" fill="{NETC[key]}"/>')
        text(x + 13, y + 0.5, tag, 10, '#fff', 'middle', 'bold')
        text(x + 34, y, f'{dest}', 11, INK, 'start')
        text(x + 200, y, f'from {h}', 11, NOTE, 'start')
        y += 19
    y += 8
    h2('Values')
    groups = {}
    for kind, ref, _, val, _ in PARTS:
        if kind in 'RCD':
            groups.setdefault((kind, val), []).append(ref)
    for (kind, val), refs in groups.items():
        text(x, y, ', '.join(sorted(refs, key=lambda r: (r[0], int(r[1:])))), 11, INK, 'start', 'bold')
        text(x + 90, y, val, 11, INK, 'start')
        if kind == 'R':
            for k, b in enumerate(BANDS[val]):
                svg.append(f'<rect x="{x + 150 + k * 13}" y="{y - 6}" width="11" height="12" fill="{BAND[b]}" '
                           f'stroke="#999" stroke-width="0.5"/>')
            text(x + 222, y, '5-band, 1%', 10, NOTE, 'start')
        y += 18
    text(x, y, 'J1, U1, U2 (MCP6002 in DIP-8 socket)', 11, NOTE, 'start')
    y += 26
    h2('Key')
    items = [('link', NETC['g'], 'Insulated wire link, GND'), ('link', NETC['p'], 'Insulated wire link, 3V3'),
             ('link', NETC['v'], 'Insulated wire link, VB (1.40 V)')]
    for _, col, s in items:
        svg.append(f'<line x1="{x}" y1="{y}" x2="{x + 26}" y2="{y}" stroke="{col}" stroke-width="4" '
                   f'stroke-linecap="round"/>')
        text(x + 34, y, s, 11, INK, 'start')
        y += 19
    svg.append(f'<circle cx="{x + 13}" cy="{y}" r="7" fill="#9cc3e6" stroke="#4a6f94"/>')
    text(x + 34, y, 'Resistor standing on end (body on the circled hole)', 11, INK, 'start')
    y += 19
    svg.append(f'<rect x="{x}" y="{y - 6}" width="26" height="12" rx="6" fill="#9cc3e6" stroke="#4a6f94"/>')
    text(x + 34, y, 'Resistor lying flat (colour bands shown)', 11, INK, 'start')
    y += 19
    svg.append(f'<rect x="{x + 2}" y="{y - 5}" width="22" height="10" rx="2" fill="#e98b4f"/>'
               f'<rect x="{x + 18}" y="{y - 5}" width="3" height="10" fill="#111"/>')
    text(x + 34, y, 'Diode: the band is the cathode (K) end', 11, INK, 'start')
    y += 19
    svg.append(f'<circle cx="{x + 13}" cy="{y}" r="8" fill="#fff" stroke="#c0392b" stroke-dasharray="3 2"/>'
               f'<circle cx="{x + 13}" cy="{y}" r="4" fill="#fff" stroke="#555" stroke-width="1.5"/>')
    text(x + 34, y, 'Mounting hole (3 mm) and its 6.6 mm keep-out', 11, INK, 'start')
    y += 30

    h2('Build notes')
    notes = [
        'Rows a–e of each numbered row are joined underneath, as are f–j. Rails are',
        'joined end to end. Nothing needs cutting.',
        'Rail holes are drawn level with each row; if the real board differs, use the nearest one.',
        'Rails: use them as drawn (outer = 3V3, inner = GND), whatever + / − the silkscreen shows.',
        'H1–H3 take M3 screws or standoffs; keep the dashed circles clear on both sides.',
        '1. Fit the VB link (c20 → g21) first, then the DIP socket over it.',
        '2. Wire links, then low parts (diodes, resistors), then capacitors,',
        '   socket, J1 and U1 last.',
        '3. C1–C8 have 5 mm leads: bend them in to 2.5 mm where the drawing',
        '   puts a capacitor across two neighbouring rows.',
        '4. J1: red ribbon stripe goes to row 4 (the −12 V pins, outlined red).',
        '5. U1 body covers b11–b15 and d11–d15; keep those holes empty.',
        '6. Before fitting U2 and the ESP32: power up from the rack and check',
        '   W1 ≈ 5 V, and after connecting 3V3 that pin 3 of the socket ≈ 1.40 V.',
        '7. Keep jack wires short and twist each tip with its sleeve wire.',
        '8. W1–W5 go to the board’s 1.25 mm sockets P2, P3, P4 on PicoBlade leads.',
        '   Match pin 1 to the board’s silkscreen before plugging in.',
    ]
    for s in notes:
        row(s, NOTE if not s[:1].isdigit() else INK, 11, 17)


if __name__ == '__main__':
    n = check()
    draw()
    with open(OUT, 'w', encoding='utf-8') as fh:
        fh.write('\n'.join(svg))
    print(f'netlist check passed ({n} pins), wrote {OUT}')
