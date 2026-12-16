#!/usr/bin/env python3
"""mkkns.py - generates src/kns_data.c/h for KNS Racing.

Tiles (512): BIOS font 0-127 | road (per track) | horizon (per track) |
scenery (per track) | machine (per machine) | UI. Per-track and per-machine
blocks share one slot each and are reloaded when the race starts.
"""
import os, sys, math
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "design"))
import art as A

SRC = os.path.join(HERE, "..", "src")
NF = 100
TILE_BASE = 128
STEP = A.STEP

def word(px):
    w = 0
    for c in px:
        w = (w << 2) | int(c)
    return w

def tiles_from(idx):
    out = []
    h, w = idx.shape
    for ty in range(h // 8):
        for tx in range(w // 8):
            out.append([word(idx[ty * 8 + r, tx * 8:tx * 8 + 8]) for r in range(8)])
    return out

def dedupe(idx, base, table, index):
    h, w = idx.shape
    nums = []
    for ty in range(h // 8):
        row = []
        for tx in range(w // 8):
            t = tuple(word(idx[ty * 8 + r, tx * 8:tx * 8 + 8]) for r in range(8))
            if t not in index:
                index[t] = len(table)
                table.append(t)
            row.append(base + index[t])
        nums.append(row)
    return nums

def c4(t):
    return "RGB(%d,%d,%d)" % tuple(t)

def scale_idx(a, s):
    h, w = a.shape
    nw, nh = max(1, int(round(w * s))), max(1, int(round(h * s)))
    return np.array(Image.fromarray(a).resize((nw, nh), Image.NEAREST))

def parts_of(idx, base, table, index):
    """non-empty 8x8 parts, offsets from the bottom-centre anchor"""
    h, w = idx.shape
    H8, W8 = (h + 7) // 8 * 8, (w + 7) // 8 * 8
    pad = np.zeros((H8, W8), np.uint8)
    pad[H8 - h:H8, (W8 - w) // 2:(W8 - w) // 2 + w] = idx
    parts = []
    for ty in range(H8 // 8):
        for tx in range(W8 // 8):
            blk = pad[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8]
            if not blk.any():
                continue
            t = tuple(word(blk[r]) for r in range(8))
            if t not in index:
                index[t] = len(table)
                table.append(t)
            parts.append((tx * 8 - W8 // 2, ty * 8 - H8, base + index[t]))
    return parts

for t in A.TRACKS:
    A.build(t)

# ------------------------------------------------------------------ road
def road_texture(tr):
    tex = np.zeros((104, 256), np.uint8)
    wf = tr["width"]
    lanes = {"tt": "centre", "circuit": "none"}[tr["kind"]]
    if tr["disc"] == 2:
        lanes = "oval"
    if tr.get("jam"):
        lanes = "motorway"
    for r in range(1, NF + 1):
        hw = wf * ((r * 166) >> 8)
        vw = max(1.0, hw * 0.12)
        lw = max(0.6, hw * 0.035)
        y = r - 1
        for x in range(256):
            d = abs(x - 128 + 0.5)
            if d < hw:
                c = 1
                if lanes == "centre" and d < lw:
                    c = 3
                if lanes == "oval" and abs(d - hw / 3.0) < lw:
                    c = 3
                if lanes == "motorway":
                    xl = x - 128 + 0.5                 # -hw..hw; the left quarter is the bus lane
                    if xl < -hw * 0.5:
                        c = 3
                    elif abs(xl) < lw or abs(xl - hw * 0.5) < lw:
                        c = 2                               # lane lines: the concrete colour
                tex[y, x] = c
            elif d < hw + vw:
                tex[y, x] = 3
            else:
                tex[y, x] = 2
    return tex

roads = []
for tr in A.TRACKS:
    table, index = [], {}
    rows = dedupe(road_texture(tr), TILE_BASE, table, index)
    roads.append((table, rows))
MAX_ROAD = max(len(r[0]) for r in roads)

# ------------------------------------------------------------------ horizons
SKY_BASE = TILE_BASE + MAX_ROAD
skies = []
for i, tr in enumerate(A.TRACKS):
    table, index = [], {}
    rows = dedupe(A.horizon(tr["horizon"], seed=3 + i), SKY_BASE, table, index)
    skies.append((table, rows))
MAX_SKY = max(len(s[0]) for s in skies)

# ------------------------------------------------------------------ scenery
SCEN_BASE = SKY_BASE + MAX_SKY
LOD_S = (0.5, 0.28, 0.15, 0.08)
scen = []
for tr in A.TRACKS:
    table, index = [], {}
    kinds = list(tr["scenery"]) + [("fans", 3, "fans")]
    allparts = []
    for name, pal, role in kinds:
        art = A.ART[name]()
        lods = [parts_of(scale_idx(art, s), SCEN_BASE, table, index) for s in LOD_S]
        allparts.append((lods, pal))
    scen.append((table, allparts))
MAX_SCEN = max(len(s[0]) for s in scen)

# ------------------------------------------------------------------ machines
VEH_BASE = SCEN_BASE + MAX_SCEN
FAR = {"bike": ((12, 12, 2, 2), (6, 6, 1, 1), (3, 3, 1, 1)),
       "open": ((16, 8, 2, 1), (8, 4, 1, 1), (4, 2, 1, 1)),
       "stock": ((16, 8, 2, 1), (8, 4, 1, 1), (4, 2, 1, 1))}
vehs = []
for m in A.MACHINES:
    frames = A.machine_frames(m["kind"])
    h, w = frames[0].shape
    table = []
    for f in frames:
        table += tiles_from(f)
    far_at = []
    for (fw, fh, cw, ch) in FAR[m["kind"]]:
        small = scale_idx(frames[0], fw / float(w))[:fh, :fw]
        box = np.zeros((ch * 8, cw * 8), np.uint8)
        x0 = (cw * 8 - small.shape[1]) // 2
        box[ch * 8 - small.shape[0]:, x0:x0 + small.shape[1]] = small
        far_at.append((len(table), cw, ch))
        table += tiles_from(box)
    boom = len(table)
    for n in (0, 1):
        table += tiles_from(A.explosion(n))           # 3x3 tiles each, palette 3
    vehs.append(dict(table=table, tw=w // 8, th=h // 8, nframes=len(frames), far=far_at, boom=boom))
MAX_VEH = max(len(v["table"]) for v in vehs)

# ------------------------------------------------------------------ UI
UI_BASE = VEH_BASE + MAX_VEH
FONT5 = {
 '0': ["###", "#.#", "#.#", "#.#", "#.#", "#.#", "###"], '1': [".#.", "##.", ".#.", ".#.", ".#.", ".#.", "###"],
 '2': ["###", "..#", "..#", "###", "#..", "#..", "###"], '3': ["###", "..#", "..#", "###", "..#", "..#", "###"],
 '4': ["#.#", "#.#", "#.#", "###", "..#", "..#", "..#"], '5': ["###", "#..", "#..", "###", "..#", "..#", "###"],
 '6': ["###", "#..", "#..", "###", "#.#", "#.#", "###"], '7': ["###", "..#", "..#", ".#.", ".#.", ".#.", ".#."],
 '8': ["###", "#.#", "#.#", "###", "#.#", "#.#", "###"], '9': ["###", "#.#", "#.#", "###", "..#", "..#", "###"],
 'A': [".#.", "#.#", "#.#", "###", "#.#", "#.#", "#.#"], 'B': ["##.", "#.#", "#.#", "##.", "#.#", "#.#", "##."],
 'V': ["#.#", "#.#", "#.#", "#.#", "#.#", ".#.", ".#."], 'C': ["###", "#..", "#..", "#..", "#..", "#..", "###"],
 'D': ["##.", "#.#", "#.#", "#.#", "#.#", "#.#", "##."], 'E': ["###", "#..", "#..", "##.", "#..", "#..", "###"],
 'F': ["###", "#..", "#..", "##.", "#..", "#..", "#.."], 'G': ["###", "#..", "#..", "#.#", "#.#", "#.#", "###"],
 'H': ["#.#", "#.#", "#.#", "###", "#.#", "#.#", "#.#"], 'I': ["###", ".#.", ".#.", ".#.", ".#.", ".#.", "###"],
 'K': ["#.#", "#.#", "##.", "#..", "##.", "#.#", "#.#"], 'L': ["#..", "#..", "#..", "#..", "#..", "#..", "###"],
 'M': ["#...#", "##.##", "#.#.#", "#...#", "#...#", "#...#", "#...#"],
 'N': ["#..#", "##.#", "##.#", "#.##", "#.##", "#..#", "#..#"], 'O': ["###", "#.#", "#.#", "#.#", "#.#", "#.#", "###"],
 'P': ["###", "#.#", "#.#", "###", "#..", "#..", "#.."], 'R': ["###", "#.#", "#.#", "##.", "#.#", "#.#", "#.#"],
 'S': ["###", "#..", "#..", "###", "..#", "..#", "###"], 'T': ["###", ".#.", ".#.", ".#.", ".#.", ".#.", ".#."],
 'U': ["#.#", "#.#", "#.#", "#.#", "#.#", "#.#", "###"], 'W': ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
 'Y': ["#.#", "#.#", "#.#", ".#.", ".#.", ".#.", ".#."], '/': ["..#", "..#", ".#.", ".#.", ".#.", "#..", "#.."],
 ' ': [], ':': ["...", ".#.", "...", "...", "...", ".#.", "..."], '.': ["...", "...", "...", "...", "...", "...", ".#."],
 '+': ["...", "...", ".#.", "###", ".#.", "...", "..."], '-': ["...", "...", "...", "###", "...", "...", "..."],
}
FONT_CHARS = "0123456789ABCDEFGHIKLMNOPRSTUVWY/ :.+-"

def glyph_tile(ch):
    g = FONT5[ch]
    t = np.ones((8, 8), np.uint8)
    w = len(g[0]) if g else 0
    x0 = (8 - w) // 2
    for y, row in enumerate(g):
        for x, c in enumerate(row):
            if c == '#':
                t[y, x0 + x] = 2
    return [word(t[r]) for r in range(8)]

ui = []
font_at = {}
for ch in FONT_CHARS:
    font_at[ch] = len(ui)
    ui.append(glyph_tile(ch))

def arrow(right):
    a = np.ones((16, 16), np.uint8)
    for y in range(16):
        for x in range(16):
            xx = x if right else 15 - x
            if 2 <= y <= 13:
                if xx >= 8 and abs(y - 7.5) <= (15 - xx) * 0.9 + 0.5:
                    a[y, x] = 2
                elif 2 <= xx < 8 and 5 <= y <= 10:
                    a[y, x] = 2
    return a
ARROW_L = len(ui); ui += tiles_from(arrow(False))
ARROW_R = len(ui); ui += tiles_from(arrow(True))
TACH = len(ui)
for pos in range(6):
    for state in range(3):
        t = np.ones((8, 8), np.uint8)
        for s in range(2):
            k = pos * 2 + s
            h = 3 + k // 2
            col = 3 if s < state else 2
            x0 = 1 + s * 4
            for y in range(8 - h, 8):
                t[y, x0:x0 + 2] = col
        ui.append([word(t[r]) for r in range(8)])
BLACK = font_at[' ']

def light(fill, ring):
    t = np.zeros((8, 8), np.uint8)
    for y in range(8):
        for x in range(8):
            d = (x - 3.5) ** 2 + (y - 3.5) ** 2
            if d <= 12.5:
                t[y, x] = fill if d <= 8 else ring
    return [word(t[r]) for r in range(8)]
LIGHT_RED = len(ui); ui.append(light(1, 3))       # palette 3: red, black, white
LIGHT_OFF = len(ui); ui.append(light(2, 3))
BAR_FULL = len(ui); ui.append([0, 0, 0x3FFC, 0x3FFC, 0x3FFC, 0x3FFC, 0, 0])
BAR_EMPTY = len(ui); ui.append([0, 0, 0x1554, 0x1554, 0x1554, 0x1554, 0, 0])
PROG = len(ui)
for tick in (0, 1):
    for n in range(9):
        t = np.zeros((8, 8), np.uint8)
        t[3:6, :] = 1
        t[3:6, :n] = 2
        if tick:
            t[1:7, 0] = 3
        ui.append([word(t[r]) for r in range(8)])
N_UI = len(ui)
TOP = UI_BASE + N_UI
print("road %d at %d | sky %d at %d | scenery %d at %d | machine %d at %d | ui %d at %d | top %d/512"
      % (MAX_ROAD, TILE_BASE, MAX_SKY, SKY_BASE, MAX_SCEN, SCEN_BASE, MAX_VEH, VEH_BASE, N_UI, UI_BASE, TOP))
assert TOP <= 512

# ------------------------------------------------------------------ torque
def torque(f):
    return 0.55 + 0.45 * math.sin(math.pi * min(1.0, f) * 0.66)

# ------------------------------------------------------------------ write
H = ["/* GENERATED by tools/mkkns.py - do not hand edit */",
     "#ifndef KNS_DATA_H", "#define KNS_DATA_H", '#include "ngpc.h"', "",
     "#define NFLOOR      %d" % NF, "#define ROW_BLANK   100", "#define ROAD_MAP_ROWS 13",
     "#define STEP        %d" % STEP,
     "#define TILE_BASE   %d" % TILE_BASE, "#define MAX_ROAD    %d" % MAX_ROAD,
     "#define SKY_BASE    %d" % SKY_BASE, "#define MAX_SKY     %d" % MAX_SKY,
     "#define SCEN_BASE   %d" % SCEN_BASE, "#define MAX_SCEN    %d" % MAX_SCEN,
     "#define VEH_BASE    %d" % VEH_BASE, "#define MAX_VEH     %d" % MAX_VEH,
     "#define UI_BASE     %d" % UI_BASE, "#define N_UI        %d" % N_UI,
     "#define T_FONT0     (UI_BASE + 0)   /* \"%s\" */" % FONT_CHARS,
     "#define FONT_CHARS  \"%s\"" % FONT_CHARS,
     "#define T_ARROW_L   (UI_BASE + %d)" % ARROW_L, "#define T_ARROW_R   (UI_BASE + %d)" % ARROW_R,
     "#define T_TACH      (UI_BASE + %d)" % TACH, "#define T_BLACK     (UI_BASE + %d)" % BLACK,
     "#define T_LIGHT_RED (UI_BASE + %d)" % LIGHT_RED, "#define T_LIGHT_OFF (UI_BASE + %d)" % LIGHT_OFF,
     "#define T_BAR       (UI_BASE + %d)" % BAR_FULL, "#define T_PROG      (UI_BASE + %d)" % PROG,
     "#define N_TRACKS    %d" % len(A.TRACKS), "#define N_MACH      %d" % len(A.MACHINES),
     "#define N_KINDS     5", "#define KIND_FANS   4",
     "#define TK_TT       0", "#define TK_CIRCUIT  1",
     "#define MK_BIKE     0", "#define MK_OPEN     1", "#define MK_STOCK    2", "",
     "typedef struct { s8 dx, dy; u16 tile; } PART;",
     "typedef struct { u8 first, n; } PARTS;",
     "typedef struct {",
     "    const char *name, *sub;",
     "    u8 disc, kind, laps, jam;",
     "    u16 width;                      /* road half width, 256 = standard */",
     "    u16 len;",
     "    u8 n_segs;",
     "    const u16 *seg_len; const s8 *seg_curve; const s8 *seg_bank;",
     "    u16 n_h; const s16 *height;",
     "    u8 n_notes; const u16 *note_z; const u8 *note_code;",
     "    u16 n_objs; const u16 *obj_z; const s16 *obj_x; const u8 *obj_kind;",
     "    u16 road_a, road_b, ground_a, ground_b, verge;",
     "    const u16 *grad;",
     "    u8 n_road; const unsigned short (*road_tiles)[8]; const u16 *road_map;",
     "    u8 n_sky; const unsigned short (*sky_tiles)[8]; const u16 *sky_map;",
     "    u16 hz1, hz2, hz3;",
     "    u8 n_scen; const unsigned short (*scen_tiles)[8];",
     "    const PART *parts; const PARTS *lods; const u8 *kind_pal;",
     "    u16 pal2[3];",
     "} TRACK;",
     "typedef struct {",
     "    const char *name, *short_name;",
     "    u8 kind;",
     "    u16 top; u8 acc; u8 grip; u8 brake;   /* grip x200 */",
     "    u8 n_gears; const u16 *gears;     /* ratio x100 */",
     "    u16 redline;",
     "    u8 bars[3];",
     "    u16 col[3];",
     "    u8 n_tiles; const unsigned short (*tiles)[8];",
     "    u8 tw, th, n_frames;             /* frame size in tiles */",
     "    u8 far_tile[3], far_w[3], far_h[3];",
     "    u8 boom;                         /* explosion: 2 frames of 3x3 tiles, palette 3 */",
     "    const u8 (*pull)[16];            /* torque x sqrt(ratio), 64 = 1.0 */",
     "} MACH;",
     "extern const u16 z_of_r[NFLOOR + 1];", "extern const u16 hw_of_r[NFLOOR + 1];",
     "extern const unsigned short ui_tiles[N_UI][8];",
     "extern const TRACK tracks[N_TRACKS];", "extern const MACH machs[N_MACH];",
     "extern const u16 rival_col[2][3];",
     "#endif", ""]

C = ["/* GENERATED by tools/mkkns.py - do not hand edit */", '#include "kns_data.h"', ""]
def emit_tiles(name, tiles):
    C.append("static const unsigned short %s[%d][8] = {" % (name, max(1, len(tiles))))
    for t in tiles:
        C.append("  {" + ",".join("0x%04X" % v for v in t) + "},")
    if not tiles:
        C.append("  {0}")
    C.append("};")

C.append("const u16 z_of_r[NFLOOR + 1] = {0," + ",".join(str(min(65535, 16384 // r)) for r in range(1, NF + 1)) + "};")
C.append("const u16 hw_of_r[NFLOOR + 1] = {0," + ",".join(str((r * 166) >> 8) for r in range(1, NF + 1)) + "};")
C.append("const unsigned short ui_tiles[N_UI][8] = {")
for t in ui:
    C.append("  {" + ",".join("0x%04X" % v for v in t) + "},")
C.append("};")
C.append("const u16 rival_col[2][3] = {{%s},{%s}};" % (",".join(c4(c) for c in A.RIVAL_PAL[1]), ",".join(c4(c) for c in A.RIVAL_PAL[3])))

def arr(ctype, name, vals, per=16):
    C.append("static const %s %s[%d] = {" % (ctype, name, max(1, len(vals))))
    vals = list(vals) or [0]
    for i in range(0, len(vals), per):
        C.append("  " + ",".join(str(int(v)) for v in vals[i:i + per]) + ",")
    C.append("};")

TR = []
for ti, tr in enumerate(A.TRACKS):
    p = "t%d_" % ti
    segs = tr["segs"]
    arr("u16", p + "seg_len", [s[0] for s in segs]); arr("s8", p + "seg_curve", [s[1] for s in segs])
    arr("s8", p + "seg_bank", [s[3] for s in segs])
    arr("s16", p + "height", tr["height"])
    arr("u16", p + "note_z", [n[0] for n in tr["notes"]]); arr("u8", p + "note_code", [n[1] for n in tr["notes"]])
    arr("u16", p + "obj_z", [o[0] for o in tr["objs"]]); arr("s16", p + "obj_x", [o[1] for o in tr["objs"]])
    arr("u8", p + "obj_kind", [o[2] for o in tr["objs"]])
    g = A.gradient(*tr["sky"])
    C.append("static const u16 %sgrad[160] = {%s};" % (p, ",".join(c4(c) for c in g)))
    rt, rrows = roads[ti]
    emit_tiles(p + "road_tiles", rt)
    arr("u16", p + "road_map", [v for row in rrows for v in row])
    st, srows = skies[ti]
    emit_tiles(p + "sky_tiles", st)
    arr("u16", p + "sky_map", [v for row in srows for v in row])
    sct, sparts = scen[ti]
    emit_tiles(p + "scen_tiles", sct)
    flat, lods = [], []
    for lodlist, pal in sparts:
        for parts in lodlist:
            lods.append((len(flat), len(parts)))
            flat += parts
    C.append("static const PART %sparts[%d] = {%s};" % (p, len(flat), ",".join("{%d,%d,%d}" % pt for pt in flat)))
    C.append("static const PARTS %slods[%d] = {%s};" % (p, len(lods), ",".join("{%d,%d}" % l for l in lods)))
    C.append("static const u8 %skind_pal[5] = {%s};" % (p, ",".join(str(pal) for _, pal in sparts)))
    assert len(flat) < 256 and len(sparts) == 5
    TR.append("  {\"%s\",\"%s\",%d,%d,%d,%d,%d,%d,%d,%sseg_len,%sseg_curve,%sseg_bank,%d,%sheight,%d,%snote_z,%snote_code,"
              "%d,%sobj_z,%sobj_x,%sobj_kind,%s,%s,%s,%s,%s,%sgrad,%d,%sroad_tiles,%sroad_map,%d,%ssky_tiles,%ssky_map,%s,%s,%s,"
              "%d,%sscen_tiles,%sparts,%slods,%skind_pal,{%s}}"
              % (tr["name"], tr["sub"], tr["disc"], 0 if tr["kind"] == "tt" else 1, tr["laps"], tr.get("jam", 0), int(tr["width"] * 256), tr["len"],
                 len(segs), p, p, p, len(tr["height"]), p, len(tr["notes"]), p, p, len(tr["objs"]), p, p, p,
                 c4(tr["road"][0]), c4(tr["road"][1]), c4(tr["ground"][0]), c4(tr["ground"][1]), c4(tr["verge"]),
                 p, len(rt), p, p, len(st), p, p, c4(tr["hz"][0]), c4(tr["hz"][1]), c4(tr["hz"][2]),
                 len(sct), p, p, p, p, ",".join(c4(c) for c in tr["pal2"])))
C.append("const TRACK tracks[N_TRACKS] = {"); C += [t + "," for t in TR]; C.append("};")

MC = []
KIND = {"bike": 0, "open": 1, "stock": 2}
for mi, m in enumerate(A.MACHINES):
    p = "m%d_" % mi
    v = vehs[mi]
    emit_tiles(p + "tiles", v["table"])
    arr("u16", p + "gears", m["gears"])
    top_ratio = m["gears"][-1]
    rows = []
    for gi, gr in enumerate(m["gears"]):
        rows.append("{" + ",".join(str(min(255, int(round(64 * torque(i / 15.0) * math.sqrt(gr / float(top_ratio))))))
                                   for i in range(16)) + "}")
    C.append("static const u8 %spull[%d][16] = {%s};" % (p, len(rows), ",".join(rows)))
    far = v["far"]
    MC.append("  {\"%s\",\"%s\",%d,%d,%d,%d,%d,%d,%sgears,%d,{%d,%d,%d},{%s},%d,%stiles,%d,%d,%d,{%d,%d,%d},{%d,%d,%d},{%d,%d,%d},%d,%spull}"
              % (m["name"], m["short"], KIND[m["kind"]], m["top"], m["acc"], int(m["grip"] * 200), m["brake"],
                 len(m["gears"]), p, m["redline"], m["bars"][0], m["bars"][1], m["bars"][2],
                 ",".join(c4(c) for c in m["pal"]), len(v["table"]), p, v["tw"], v["th"], v["nframes"],
                 far[0][0], far[1][0], far[2][0], far[0][1], far[1][1], far[2][1], far[0][2], far[1][2], far[2][2], v["boom"], p))
C.append("const MACH machs[N_MACH] = {"); C += [m + "," for m in MC]; C.append("};")

open(os.path.join(SRC, "kns_data.h"), "w").write("\n".join(H))
open(os.path.join(SRC, "kns_data.c"), "w").write("\n".join(C) + "\n")
for t in A.TRACKS:
    print("  %-16s len %5d  segs %2d  objs %4d  notes %2d  h %d..%d" % (t["name"], t["len"], len(t["segs"]), len(t["objs"]), len(t["notes"]), min(t["height"]), max(t["height"])))
