"""KNS Racing - tracks, machines and art (all original, Studio So Not Kansai).

Art is drawn straight into palette indices (0 = see-through, 1..3 = the
palette's three colours) so it maps 1:1 onto NGPC tiles. Sprite palettes:
  0  the player's machine        (body, black, white)
  1  rival livery A + blue scenery (blue, black, white)
  2  the track's own scenery     (three colours per track)
  3  rival livery B, crowds, barriers, lights, sprite text (red, black, white)
"""
import math
import numpy as np

STEP = 40

# ---------------------------------------------------------------- helpers
def canvas(w, h):
    return np.zeros((h, w), np.uint8)

def rect(a, x0, y0, x1, y1, c):
    a[max(0, y0):max(0, y1), max(0, x0):max(0, x1)] = c

def from_rows(rows, key):
    h, w = len(rows), len(rows[0])
    a = canvas(w, h)
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            a[y, x] = key.get(ch, 0)
    return a

KEY = {'.': 0, 'B': 1, 'K': 2, 'W': 3}

# ---------------------------------------------------------------- machines
BIKE = [
    "......WWWW......",
    ".....WWWWWW.....",
    ".....WBBBBW.....",
    ".....WWWWWW.....",
    "......KKKK......",
    "....BBBBBBBB....",
    "...BBBWWWWBBB...",
    "...BBBBBBBBBB...",
    "..KBBBBBBBBBBK..",
    "..KK.BBBBBB.KK..",
    ".....BBBBBB.....",
    "....KBBBBBBK....",
    "...KKBWWWWBKK...",
    "...KK.BBBB.KK...",
    "...K..KBBK..K...",
    "......KKKK......",
    ".....KKKKKK.....",
    ".....KKWWKK.....",
    ".....KKKKKK.....",
    ".....KKKKKK.....",
    ".....KKKKKK.....",
    "......KKKK......",
    "......KKKK......",
    ".......KK.......",
]

OPEN = [
    "...KKKKKKKKKKKKKKKKKK...",
    "...KBBBBBBBBBBBBBBBBK...",
    "...KWWWWWWWWWWWWWWWWK...",
    "...K.......KK.......K...",
    "..........BBBB..........",
    ".........BBWWBB.........",
    "..KKKK..BBBBBBBB..KKKK..",
    ".KKKKKK.BBBBBBBB.KKKKKK.",
    ".KKKKKK.BBBBBBBB.KKKKKK.",
    ".KKKKKKKKBBBBBBKKKKKKKK.",
    ".KKKKKK.KKBBBBKK.KKKKKK.",
    ".KKKKKK..KWWWWK..KKKKKK.",
    ".KKKKKK...KKKK...KKKKKK.",
    ".KKKKKK..........KKKKKK.",
    ".KKKKKK..........KKKKKK.",
    "..KKKK............KKKK..",
]

STOCK = [
    "........................",
    "......BBBBBBBBBBBB......",
    ".....BKKKKKKKKKKKKB.....",
    ".....BKWKKKKKKKKKKB.....",
    "....BBBBBBBBBBBBBBBB....",
    "..KKKKKKKKKKKKKKKKKKKK..",
    "..BBBBBBBBBBBBBBBBBBBB..",
    "..BWWWWWBBBBBBBBWWWWWB..",
    "..BBBBBBBBBBBBBBBBBBBB..",
    "..BBBBBBBWWWWWWBBBBBBB..",
    "..BBBBBBBWBBBBWBBBBBBB..",
    "..KKKKKKKKKKKKKKKKKKKK..",
    ".KKKK..............KKKK.",
    ".KKKK..............KKKK.",
    ".KKKK..............KKKK.",
    "..KK................KK..",
]

def rotate_idx(a, deg, pivot_x, pivot_y):
    """nearest-neighbour rotation of an index image about a pivot, sampled
    4x then reduced by majority so thin parts survive"""
    h, w = a.shape
    s = 4
    big = np.kron(a, np.ones((s, s), np.uint8))
    H, W = big.shape
    out = np.zeros_like(big)
    r = math.radians(deg)
    cs, sn = math.cos(r), math.sin(r)
    px, py = pivot_x * s, pivot_y * s
    ys, xs = np.mgrid[0:H, 0:W]
    dx, dy = xs - px, ys - py
    sx = (cs * dx + sn * dy + px).round().astype(int)
    sy = (-sn * dx + cs * dy + py).round().astype(int)
    ok = (sx >= 0) & (sx < W) & (sy >= 0) & (sy < H)
    out[ok] = big[sy[ok], sx[ok]]
    small = np.zeros_like(a)
    for y in range(h):
        for x in range(w):
            blk = out[y * s:(y + 1) * s, x * s:(x + 1) * s].ravel()
            nz = blk[blk > 0]
            if len(nz) >= 6:
                small[y, x] = np.bincount(nz).argmax()
    return small

def shear_idx(a, amount, y_ref):
    """shift each row by amount * (y_ref - y) / h: the body yaws over the wheels"""
    h, w = a.shape
    out = canvas(w, h)
    for y in range(h):
        off = int(round(amount * (y_ref - y) / float(h)))
        for x in range(w):
            if 0 <= x - off < w:
                out[y, x] = a[y, x - off]
    return out

def explosion(n):
    """24x24 fireball, palette 3: 1 red flame, 2 black smoke, 3 white-hot core.
    n 0: the burst, n 1: flames lifting into smoke"""
    a = canvas(24, 24)
    rnd = np.random.default_rng(7 + n)
    blobs = []
    if n == 0:
        blobs = [(12, 15, 9, 1), (7, 12, 5, 1), (17, 12, 5, 1), (12, 8, 6, 1), (12, 15, 5, 3), (10, 12, 3, 3), (15, 11, 2, 3)]
    else:
        blobs = [(12, 7, 7, 2), (6, 9, 5, 2), (18, 8, 5, 2), (12, 15, 8, 1), (8, 18, 4, 1), (16, 18, 4, 1), (12, 17, 3, 3), (12, 4, 4, 2)]
    for (x, y, r, c) in blobs:
        for yy in range(24):
            for xx in range(24):
                d = (xx - x) ** 2 + (yy - y) ** 2
                if d < r * r and (d < (r - 1) ** 2 or rnd.random() < 0.6):
                    a[yy, xx] = c
    for k in range(10):                                 # sparks and debris
        x, y = int(rnd.integers(1, 23)), int(rnd.integers(1, 22))
        if a[y, x] == 0:
            a[y, x] = 3 if k % 2 else 2
    a[22:24, 4:20] = np.where(a[22:24, 4:20] == 0, 2, a[22:24, 4:20])   # scorch on the road
    return a

def machine_frames(kind):
    """index images: frames for the player / rivals.
       bike:  lean 0..3 (left; right is the hardware flip)
       cars:  0 straight, 1 turn left, 2 hard left (right = flip)"""
    if kind == "bike":
        b16 = from_rows(BIKE, KEY)
        base = canvas(24, 24)
        base[:, 4:20] = b16                            # 24 wide: room to lean
        fr = [base]
        for deg in (11, 22, 33):
            fr.append(rotate_idx(base, -deg, 12, 23))
        return fr
    base = from_rows(OPEN if kind == "open" else STOCK, KEY)
    return [base, shear_idx(base, -3, 13), shear_idx(base, -6, 13)]

MACHINES = [
    dict(name="SUPERBIKE", short="BIKE", kind="bike", top=7400, acc=20, grip=1.00, brake=26,
         gears=(280, 205, 160, 132, 114, 100), redline=12000,
         pal=[(15, 13, 1), (1, 1, 2), (15, 15, 15)], bars=(8, 8, 5)),
    dict(name="OPEN WHEEL", short="OPEN", kind="open", top=8000, acc=19, grip=1.25, brake=34,
         gears=(300, 225, 175, 145, 122, 108, 100), redline=15000,
         pal=[(15, 7, 1), (1, 1, 2), (15, 15, 15)], bars=(8, 7, 8)),
    dict(name="STOCK CAR", short="STOCK", kind="stock", top=7700, acc=16, grip=1.05, brake=22,
         gears=(220, 150, 118, 100), redline=9000,
         pal=[(2, 11, 3), (1, 1, 2), (15, 15, 15)], bars=(7, 5, 6)),
]
RIVAL_PAL = {1: [(2, 5, 14), (1, 1, 2), (15, 15, 15)], 3: [(14, 2, 2), (1, 1, 2), (15, 15, 15)]}

# ---------------------------------------------------------------- scenery
def tree(c_trunk=1, c_dark=2, c_light=3, w=24, h=40):
    a = canvas(w, h)
    rect(a, w // 2 - 2, h // 2, w // 2 + 2, h, c_trunk)
    for (x, y, r) in ((w * .5, h * .25, w * .4), (w * .3, h * .42, w * .3), (w * .7, h * .42, w * .3), (w * .5, h * .5, w * .3)):
        for yy in range(int(y - r), int(y + r) + 1):
            for xx in range(int(x - r), int(x + r) + 1):
                if 0 <= yy < h and 0 <= xx < w and (xx - x) ** 2 + ((yy - y) * 1.2) ** 2 < r * r:
                    a[yy, xx] = c_light if (xx + 2 * yy) % 5 == 0 else c_dark
    return a

def stone_wall():
    a = canvas(32, 12)
    rect(a, 0, 2, 32, 12, 1)
    for y in range(2, 12, 3):
        off = (y // 3) % 2 * 3
        for x in range(off, 32, 6):
            a[y, x:x + 1] = 2
            a[min(11, y + 1), x] = 2
    rect(a, 0, 0, 32, 2, 3)          # moss / turf cap
    return a

def cottage():
    a = canvas(32, 28)
    for y in range(0, 12):                         # roof (black)
        w = 4 + y * 14 // 12
        rect(a, 16 - w, y, 16 + w, y + 1, 2)
    rect(a, 3, 12, 29, 28, 3)                      # whitewash
    rect(a, 13, 18, 19, 28, 1)                     # red door
    for x0 in (6, 22):
        rect(a, x0, 16, x0 + 4, 21, 2)             # windows
    rect(a, 23, 0, 26, 6, 3)                       # chimney
    return a

def sheep():
    a = canvas(12, 8)
    rect(a, 1, 1, 10, 6, 3)
    rect(a, 9, 0, 12, 4, 2)
    for x in (2, 4, 7, 9):
        rect(a, x, 6, x + 1, 8, 2)
    return a

def fans():
    a = canvas(30, 22)
    for k in range(6):
        x = 2 + k * 5
        rect(a, x, 8, x + 4, 18, 1 if k % 2 else 3)
        rect(a, x + 1, 3, x + 3, 7, 3)
        rect(a, x, 18, x + 1, 22, 2); rect(a, x + 3, 18, x + 4, 22, 2)
        if k % 2 == 0:
            rect(a, x - 1, 0, x, 8, 1)
    rect(a, 0, 0, 2, 3, 1)
    return a

def lamp():
    a = canvas(10, 36)
    rect(a, 4, 4, 6, 36, 2)
    rect(a, 1, 0, 9, 4, 3)
    rect(a, 3, 4, 7, 5, 2)
    return a

def bush():
    a = canvas(20, 10)
    for y in range(10):
        for x in range(20):
            if ((x - 10) / 10.0) ** 2 + ((y - 9) / 9.0) ** 2 < 1:
                a[y, x] = 3 if (x * 3 + y) % 7 == 0 else 2
    return a

def barrier():
    a = canvas(32, 10)
    rect(a, 0, 0, 32, 7, 3)
    for x in range(0, 32, 8):
        rect(a, x, 0, x + 4, 7, 1)
    rect(a, 0, 7, 32, 10, 2)
    return a

def billboard(c_board=1):
    a = canvas(32, 24)
    rect(a, 4, 14, 6, 24, 2); rect(a, 26, 14, 28, 24, 2)
    rect(a, 0, 0, 32, 15, c_board)
    rect(a, 0, 0, 32, 1, 3); rect(a, 0, 14, 32, 15, 3)
    # K N S in blocky white letters
    for (x, pat) in ((4, ["#..#", "#.#.", "##..", "#.#.", "#..#"]),
                     (12, ["#..#", "##.#", "#.##", "#..#", "#..#"]),
                     (20, ["####", "#...", "####", "...#", "####"])):
        for y, row in enumerate(pat):
            for i, ch in enumerate(row):
                if ch == '#':
                    rect(a, x + i * 2, 3 + y * 2, x + i * 2 + 2, 5 + y * 2, 3)
    return a

def building(lit):
    a = canvas(24, 56)
    rect(a, 0, 0, 24, 56, 1)
    for y in range(4, 52, 6):
        for x in range(3, 21, 5):
            on = ((x * 7 + y * 3) % 5 != 0) if lit else ((x + y) % 3 == 0)
            rect(a, x, y, x + 3, y + 3, 3 if on else 2)
    rect(a, 0, 0, 24, 2, 2)
    return a

def grandstand():
    a = canvas(48, 26)
    rect(a, 0, 0, 48, 3, 2)                           # roof
    rect(a, 2, 3, 4, 26, 2); rect(a, 44, 3, 46, 26, 2)
    for y in range(6, 24, 3):
        rect(a, 4, y, 44, y + 2, 1)
        for x in range(5, 43, 2):
            if (x * 5 + y) % 3:
                a[y, x] = 3                           # crowd dots
    return a

def tyres():
    a = canvas(12, 14)
    for y in range(0, 14, 4):
        rect(a, 0, y, 12, y + 3, 2)
        rect(a, 2, y + 1, 10, y + 2, 3)
    return a

def light_tower():
    a = canvas(14, 60)
    rect(a, 6, 10, 8, 60, 2)
    for y in range(12, 60, 6):
        rect(a, 4, y, 10, y + 1, 2)
    rect(a, 0, 0, 14, 10, 2)
    for y in (2, 6):
        for x in (2, 6, 10):
            rect(a, x, y, x + 2, y + 2, 3)
    return a

def fence():
    a = canvas(32, 20)
    for x in range(0, 32, 8):
        rect(a, x, 0, x + 2, 20, 3)
    for y in range(0, 16, 3):
        for x in range(0, 32, 2):
            a[y, x] = 2 if a[y, x] == 0 else a[y, x]
    rect(a, 0, 16, 32, 20, 3)
    return a

ART = {
    "wall": stone_wall, "cottage": cottage, "tree": tree, "sheep": sheep, "fans": fans,
    "lamp": lamp, "bush": bush, "barrier": barrier, "billboard": lambda: billboard(1),
    "billboard_r": lambda: billboard(1), "building": lambda: building(False), "building_n": lambda: building(True),
    "grandstand": grandstand, "tyres": tyres, "tower": light_tower, "fence": fence,
}

# ---------------------------------------------------------------- horizons
def horizon(kind, seed=3):
    """256 x 40 silhouette for scroll plane 2: 0 see-through, 1..3"""
    hh = 40
    a = np.zeros((hh, 256), np.uint8)
    rnd = np.random.default_rng(seed)
    if kind == "hills":
        for x in range(256):
            v = 18 + 8 * math.sin(x * 0.045) + 5 * math.sin(x * 0.13 + 1) + 2 * math.sin(x * 0.5)
            hk = int(v)
            a[hh - hk:hh, x] = 1
            if hk > 24:
                a[hh - hk:hh - hk + 2, x] = 3
        for x in range(256):                      # nearer, greener ridge
            v = 8 + 4 * math.sin(x * 0.09 + 2) + 2 * math.sin(x * 0.31)
            a[hh - int(v):hh, x] = 2
    elif kind == "coast":
        for x in range(256):
            d = ((x - 60) % 256)
            v = 26 - d * 0.18 if d < 120 else 0
            v += 2 * math.sin(x * 0.3)
            if v > 0:
                a[hh - int(v):hh, x] = 1
        rect(a, 30, hh - 34, 33, hh - 26, 3)       # lighthouse
        rect(a, 29, hh - 35, 34, hh - 33, 2)
        a[hh - 3:hh, :][a[hh - 3:hh, :] == 0] = 2   # the sea line
        for x in range(0, 256, 7):
            a[hh - 2, x] = 3
    elif kind in ("city", "city_n"):
        x = 0
        while x < 256:
            w = int(rnd.integers(8, 22)); ht = int(rnd.integers(10, 36))
            w = min(w, 256 - x)
            rect(a, x, hh - ht, x + w, hh, 1)
            for yy in range(hh - ht + 3, hh - 2, 4):
                for xx in range(x + 2, x + w - 2, 3):
                    if (kind == "city_n" and rnd.random() < 0.45) or (kind == "city" and rnd.random() < 0.15):
                        a[yy, xx] = 3
            if rnd.random() < 0.2:
                rect(a, x + w // 2, hh - ht - 6, x + w // 2 + 1, hh - ht, 2)   # mast
            x += w + int(rnd.integers(0, 3))
        a[hh - 3:hh, :] = 2
    elif kind in ("stands", "stands_n"):
        for x in range(256):
            band = (x // 64) % 2
            hk = 22 if band == 0 else 12
            a[hh - hk:hh, x] = 1
            if band == 0 and x % 3 == 0:
                for yy in range(hh - hk + 3, hh - 2, 3):
                    a[yy, x] = 3 if kind == "stands_n" or (x + yy) % 2 else 2
            a[hh - hk:hh - hk + 2, x] = 2
        for x0 in (20, 84, 148, 212):              # light towers
            rect(a, x0, hh - 38, x0 + 1, hh, 2)
            rect(a, x0 - 3, hh - 40, x0 + 4, hh - 36, 3)
        a[hh - 3:hh, :] = 2
    return a

def gradient(top, bot, n=160, h0=8, h1=60):
    """sky colours by line: top colour down to the horizon colour at line 60"""
    out = []
    for y in range(n):
        t = min(1.0, max(0.0, (y - h0) / float(h1 - h0)))
        out.append(tuple(int(round(top[i] + (bot[i] - top[i]) * t)) for i in range(3)))
    return out

# ---------------------------------------------------------------- tracks
# seg: (length, curve -9..9, slope, bank, fans)
def tt_course(seed, target, climb):
    rng = np.random.default_rng(seed)
    segs = [(1400, 0, 0, 0, 1)]
    z, side, h = 1400, 1, 0.0
    while z < target - 1500:
        ln = int(rng.choice([400, 500, 600, 700, 800, 1000, 1200]))
        if rng.random() < 0.35:
            cv = 0
        else:
            a = int(rng.choice([1, 2, 2, 3, 3, 4, 4, 5, 6, 7, 8]))
            side = -side if rng.random() < 0.7 else side
            cv = a * side
            if a >= 7:
                ln = int(rng.choice([300, 400]))
        frac = z / float(target)
        want = climb * math.sin(math.pi * frac)          # up the mountain and down
        sl = int(np.clip((want - h) / ln * 40 + rng.integers(-6, 7), -14, 14))
        h += sl * ln / 40.0 * 0.4 * 4.5 * 2 / math.pi
        segs.append((ln, cv, sl, 0, 1 if abs(cv) >= 5 or rng.random() < 0.15 else 0))
        z += ln
    segs.append((1500, 0, 0, 0, 1))
    return segs

def street_lap(seed, target):
    rng = np.random.default_rng(seed)
    segs = [(1600, 0, 0, 0, 1)]                            # the pit straight
    z, side = 1600, -1
    while z < target - 1400:
        ln = int(rng.choice([500, 600, 800, 1000, 1200]))
        if rng.random() < 0.4:
            cv = 0
        else:
            a = int(rng.choice([2, 3, 4, 5, 6, 7, 8, 9]))
            side = -side if rng.random() < 0.6 else side
            cv = a * side
            if a >= 7:
                ln = int(rng.choice([300, 400]))
        sl = int(rng.integers(-5, 6))
        segs.append((ln, cv, sl, 0, 1 if abs(cv) >= 6 else 0))
        z += ln
    segs.append((target - z, 0, 0, 0, 1))
    return segs

def oval_lap(straight, turn, cv, bank, back=None):
    back = back or straight
    return [(straight, 0, 0, 0, 1), (turn, cv, 0, bank, 1), (back, 0, 0, 0, 0), (turn, cv, 0, bank, 1)]

TRACKS = [
    dict(name="MOUNTAIN COURSE", sub="ISLAND ROAD RACE", disc=0, kind="tt", laps=1, width=0.75,
         segs=tt_course(11, 56000, 420), grip=1.0,
         road=[(8, 8, 8), (9, 9, 9)], ground=[(3, 9, 3), (4, 10, 3)], verge=(12, 12, 11),
         sky=((5, 9, 15), (13, 14, 15)), horizon="hills", hz=[(6, 8, 8), (3, 8, 3), (14, 15, 15)],
         pal2=[(8, 8, 7), (2, 6, 2), (5, 10, 3)],
         scenery=[("wall", 2, "edge"), ("cottage", 3, "side"), ("tree", 2, "side"), ("sheep", 3, "side")]),
    dict(name="COAST ROAD", sub="SEASIDE SPRINT", disc=0, kind="tt", laps=1, width=0.8,
         segs=tt_course(23, 48000, 200), grip=1.0,
         road=[(7, 7, 8), (8, 8, 9)], ground=[(9, 11, 5), (10, 12, 6)], verge=(13, 13, 12),
         sky=((12, 6, 10), (15, 12, 7)), horizon="coast", hz=[(5, 4, 7), (3, 6, 10), (15, 14, 10)],
         pal2=[(10, 10, 9), (4, 7, 3), (7, 10, 4)],
         scenery=[("wall", 2, "edge"), ("cottage", 3, "side"), ("lamp", 1, "side"), ("bush", 2, "side")]),
    dict(name="HARBOUR STREET", sub="STREET CIRCUIT", disc=1, kind="circuit", laps=4, width=1.0,
         segs=street_lap(5, 20000), grip=1.0,
         road=[(6, 6, 7), (7, 7, 8)], ground=[(9, 9, 9), (10, 10, 10)], verge=(14, 3, 3),
         sky=((3, 8, 15), (12, 14, 15)), horizon="city", hz=[(6, 7, 9), (4, 5, 6), (14, 15, 15)],
         pal2=[(9, 8, 7), (3, 3, 4), (13, 13, 12)],
         scenery=[("barrier", 3, "edge"), ("billboard", 1, "side"), ("building", 2, "far"), ("tyres", 3, "side")]),
    dict(name="NIGHT STREET", sub="NIGHT RACE", disc=1, kind="circuit", laps=4, width=1.0,
         segs=street_lap(9, 17000), grip=1.0,
         road=[(3, 3, 4), (4, 4, 5)], ground=[(2, 2, 3), (3, 3, 4)], verge=(13, 3, 3),
         sky=((0, 0, 3), (4, 2, 8)), horizon="city_n", hz=[(2, 2, 4), (1, 1, 2), (15, 13, 6)],
         pal2=[(3, 3, 5), (1, 1, 2), (15, 13, 6)],
         scenery=[("barrier", 3, "edge"), ("lamp", 1, "side"), ("building_n", 2, "far"), ("billboard", 1, "side")]),
    dict(name="SUPER OVAL", sub="SPEEDWAY", disc=2, kind="circuit", laps=5, width=1.4,
         segs=oval_lap(5200, 5600, -3, 24, 4400), grip=1.0,
         road=[(6, 6, 6), (7, 7, 7)], ground=[(3, 9, 3), (4, 10, 4)], verge=(14, 14, 14),
         sky=((4, 9, 15), (13, 14, 15)), horizon="stands", hz=[(7, 7, 8), (3, 3, 4), (15, 15, 15)],
         pal2=[(7, 7, 8), (3, 3, 4), (14, 14, 14)],
         scenery=[("fence", 1, "edge_r"), ("grandstand", 1, "far_r"), ("tower", 1, "far"), ("billboard", 1, "side")]),
    dict(name="SHORT TRACK", sub="NIGHT BULLRING", disc=2, kind="circuit", laps=10, width=1.3,
         segs=oval_lap(2000, 2600, -6, 40), grip=1.0,
         road=[(4, 4, 5), (5, 5, 6)], ground=[(2, 5, 2), (2, 6, 3)], verge=(14, 14, 14),
         sky=((0, 1, 4), (3, 4, 9)), horizon="stands_n", hz=[(3, 3, 5), (1, 1, 2), (15, 15, 12)],
         pal2=[(4, 4, 6), (1, 1, 2), (15, 15, 12)],
         scenery=[("fence", 1, "edge_r"), ("grandstand", 1, "far_r"), ("tower", 1, "far"), ("tyres", 3, "side")]),
]
# hidden: Down x5 on the title. The Southern Motorway at 5:15 pm.
def motorway():
    return [(800, 0, 0, 0, 0), (1200, -1, 2, 0, 0), (800, 0, -3, 0, 0), (1000, 2, 0, 0, 0), (1000, 0, 4, 0, 0),
            (800, -2, -4, 0, 0), (1200, 0, 0, 0, 0), (800, 1, 2, 0, 0), (800, 0, -2, 0, 0), (800, 0, 0, 0, 0)]
TRACKS.append(dict(name="STH MOTORWAY", sub="5:15 PM", disc=9, kind="tt", laps=1, width=1.4, jam=1,
         segs=motorway(), grip=1.0,
         road=[(6, 6, 7), (7, 7, 8)], ground=[(11, 11, 11), (12, 12, 12)], verge=(11, 3, 3),
         sky=((6, 4, 10), (15, 10, 6)), horizon="city", hz=[(5, 4, 7), (3, 3, 5), (15, 12, 7)],
         pal2=[(8, 7, 7), (3, 3, 4), (14, 12, 8)],
         scenery=[("barrier", 3, "edge"), ("billboard", 1, "side"), ("building", 2, "far"), ("lamp", 1, "side")]))
DISC_NAMES = ["SUPERBIKE", "OPEN WHEEL", "STOCK"]

def build(tr):
    """per-STEP arrays, pace notes, scenery objects"""
    heights, curves = [], []
    h = 0.0
    for (ln, cv, sl, bank, fa) in tr["segs"]:
        n = ln // STEP
        for k in range(n):
            t = (k + 0.5) / n
            h += sl * STEP / 100.0 * math.sin(math.pi * t) * 4.5
            heights.append(h)
    heights = np.array(heights)
    if tr["kind"] == "circuit":                     # close the loop: end where it began
        n = len(heights)
        heights = heights - np.linspace(0, heights[-1] - heights[0], n)
    heights -= heights.min()
    tr["height"] = [int(round(v)) for v in heights]
    tr["len"] = sum(s[0] for s in tr["segs"])
    tr["len"] -= tr["len"] % STEP
    notes, z = [], 0
    if tr["kind"] == "tt":
        for (ln, cv, sl, bank, fa) in tr["segs"]:
            if cv:
                a = abs(cv)
                code = 1 if a <= 2 else (0 if a <= 4 else (2 if a == 5 else (3 if a == 6 else 4)))
                notes.append((z, code | (0x80 if cv > 0 else 0)))
            z += ln
    tr["notes"] = notes
    rnd = np.random.default_rng(len(tr["name"]) * 13)
    W = tr["width"] * 256
    objs = []
    seg_at = []
    for (ln, cv, sl, bank, fa) in tr["segs"]:
        seg_at += [(fa, bank)] * (ln // STEP)
    kinds = tr["scenery"]
    for z in range(160, tr["len"] - 120, 40):
        i = min(len(seg_at) - 1, z // STEP)
        fa = seg_at[i][0]
        for ki, (name, pal, role) in enumerate(kinds):
            for side in (-1, 1):
                if role.endswith("_r") and side < 0:
                    continue
                if role.startswith("edge"):
                    if z % 120 == 40:
                        objs.append((z, int(side * (W + 50)), ki))
                elif role.startswith("far"):
                    if rnd.random() < 0.035:
                        objs.append((z + int(rnd.integers(0, 40)), int(side * (W + 260 + rnd.random() * 300)), ki))
                elif rnd.random() < 0.045:
                    objs.append((z + int(rnd.integers(0, 40)), int(side * (W + 110 + rnd.random() * 240)), ki))
        if fa and rnd.random() < 0.18:
            side = -1 if rnd.random() < 0.5 else 1
            objs.append((z + 20, int(side * (W + 85)), len(kinds)))      # fans, kind index = last
    objs.sort()
    tr["objs"] = objs
    return tr
