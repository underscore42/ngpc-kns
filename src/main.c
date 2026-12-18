/* main.c - KNS Racing for the Neo Geo Pocket Color
 * Studio So Not Kansai (Kansai Not So). Original IP.
 *
 * Three machines on one engine: SUPERBIKE (lean to steer, crashes), OPEN
 * WHEEL (grip and brakes), STOCK CAR (banked ovals, drafting). Six tracks:
 * two island road courses (time trial against riders on the road), two
 * street circuits, two ovals (laps against 7 cars).
 *
 * Engine: Southern Cross Rally's raster road (hills, crests, scenery, ground
 * and kerb bands), now with laps that wrap, rivals, per-line tilt (banking
 * and bike lean) and a depth-sorted sprite list.
 *
 * Race:  A throttle, B brake, Left/Right steer (bike: lean), Up tuck (bike),
 *        Down handbrake (cars, Auto) - Manual: Up/Down shift, A+B handbrake.
 *        Option retires.
 * Title: Konami code opens every machine on every track.
 */

#define CARTHDR_IMPL
#include "carthdr.h"
#include "ngpc.h"
#include "library.h"
#include "kns_data.h"
#include "sound.h"

/* ---- registers --------------------------------------------------------- */
#define R_TRUN     (*(volatile u8 *)0x0020)
#define R_TREG0    (*(volatile u8 *)0x0022)
#define R_T01MOD   (*(volatile u8 *)0x0024)
#define R_INTET10  (*(volatile u8 *)0x0073)
#define R_SCR1_X   (*(volatile u8 *)0x8032)
#define R_SCR1_Y   (*(volatile u8 *)0x8033)
#define R_SCR2_X   (*(volatile u8 *)0x8034)
#define R_SCR2_Y   (*(volatile u8 *)0x8035)
#define R_RAS_Y    (*(volatile u8 *)0x8009)
#define R_COL1     (*(volatile u16 *)0x8282)
#define R_COL2     (*(volatile u16 *)0x8284)
#define R_COL3     (*(volatile u16 *)0x8286)
#define SPR_RAM    ((volatile u8 *)0x8800)   /* 4 bytes a sprite */
#define SPR_COL    ((volatile u8 *)0x8C00)   /* palette a sprite */

#define SHOW_IDLE  0           /* 1: spare-CPU count in place of km/h */
#define RASTER_LEVEL 5
#define LINES      152
#define HZ         52
#define HZ_MIN     44
#define HZ_MAX     60
#define PLAYER_Z   190
#define ZFAR       4096
#define ROWB       102
#define GRID_GAP   120         /* between grid slots */
#define GRID_LINE  (PLAYER_Z + 7 * GRID_GAP)   /* the line: front of the grid */

#define MAP_TIME   14
#define MAP_BOX    15
#define MAP_HUD    18
#define TIME_Y0    1
#define BOX_Y0     14
#define HUD_Y0     140

#define PAL_ROAD   0
#define PAL_TXT    2
#define PAL_HI     3
#define PAL_BOX    4
#define PAL_BOXW   5
#define PAL_TACH   6
#define PAL_AHEAD  9
#define PAL_BEHIND 10
#define PAL_PROG   11
#define PAL_BOXG   12
#define PAL_BOXR   13
#define BOX_T      150

/* sprites: player 0-8, world 9-58 (rivals, ghost, scenery by depth), lights 59-63 */
#define SPR_ME     0
#define SPR_WORLD  9
#define N_WORLD    50
#define SPR_LIGHTS 59
#define N_SPR      64
#define F_ON       1
#define F_FLIP     2

#define SHIFT_T    6
#define STEER      11
#define CD_STEP    40U         /* a red light every 40 frames, 5 of them */
#define CD_GO      (CD_STEP * 6)

#define MAX_RIV    7
#define MAX_CARS   40          /* rivals, or the 5:15 traffic */
#define BUS_T      90          /* frames in the bus lane before the cop gets you */
#define G_EVERY_SH 4
#define G_MAX      420

#define ST_TITLE   0
#define ST_MACH    1
#define ST_TRACK   2
#define ST_RACE    3
#define ST_RESULT  4
#define ST_RECORDS 5

#define MODE_RACE  0
#define MODE_TT    1           /* time trial: no rivals, ghost on */

/* ---- per-line tables --------------------------------------------------- */
static u8  tab_x[2][LINES];
static u8  tab_y[2][LINES];
static u16 tab_c1[2][LINES];
static u16 tab_c2[2][LINES];
static u16 tab_c3[2][LINES];
static u8  tab_hz[2], tab_goff[2];
static volatile u8 front;
static u8  * volatile isr_x;
static u8  * volatile isr_y;
static u16 * volatile isr_c1;
static u16 * volatile isr_c2;
static u16 * volatile isr_c3;
static volatile u8 isr_hz, isr_goff;
static volatile u16 isr_below;
static const u16 * volatile grad;
static volatile u8 ras_adj;
static volatile u8 raster_on;
static u16 below, verge_a, verge_b;

static s16 samp_y[NFLOOR + 1];
static s16 samp_cx[NFLOOR + 1];
static s16 samp_clip[NFLOOR + 1];

typedef struct { u16 tile; u8 x, y, pal, f; } SPR;
static SPR pend[N_SPR];

/* where on the lap: segment index and the local z it starts at */
typedef struct { u8 seg; u16 segz; } TPOS;

typedef struct {
    u32 z;                     /* absolute: the car itself, not a camera */
    s16 px, speed, want;
    u16 top;
    TPOS tp;
    u8 lap, pal, frame, done, flip;
    u16 zf;
    u16 fin;                   /* frame it finished */
    u16 t0;                    /* head start, frames (time trial riders) */
} RIVAL;
static RIVAL riv[MAX_CARS];
static u8 n_riv;

/* ---- state ------------------------------------------------------------- */
static const TRACK *T;
static const MACH *M;
static u8  trk, mach, manual, mode, open_all, jam_open;
static u8  bus_t, cop_t;
static u8  notes_on;                  /* pace notes on the road courses: off by default */
static u32 camz;
static u16 zfrac, cam_local;
static TPOS ptp, ctp;
static s8 sh_line[LINES];
static u32 obj_base;
static s16 speed, px, lean;
static u8  slip, gear, shifting, frame_me, flip_me, tuck;
static u16 rpm;
static u16 ratio_q[7], vmax[7];
static u16 hlim, shift_up, shift_dn;
static s8  tilt;
static u16 sky_x;
static u8  started, done, cd_t, crash_t;
static u16 race_fr, lap_fr0, best_lap, last_lap;
static u8  lap, pos, last_pos;
static u32 lap_next, fin_z;
static u8  note_i, box_note, box_band, box_on, box_t;
static u16 obj_i;
static u16 last_speed_shown;
static u8  last_gear_shown, last_tach_shown, prog_last;
static u8  state, drafting;
static u16 idle_last;

/* ghost: one slot, the last track + machine raced in time trial */
static u8  g_dz[G_MAX];
static s8  g_px[G_MAX];
static u16 g_n, g_time;
static u8  g_trk, g_mach;          /* set in main(): no initialised data on hardware */
static u8  r_dz[G_MAX];
static s8  r_px[G_MAX];
static u16 r_n, r_fr0;
static u32 r_lastz, g_z0;
static u16 gh_i, gd_i;
static u32 gh_z, gd_z;
static u8  new_ghost;

static u8 game_snd;
static void gsfx(u8 id) { if (game_snd) sfx(id); }

/* ---- helpers ----------------------------------------------------------- */
static s32 sar32(s32 v, u8 n) {
    u32 m;
    if (v >= 0) { m = (u32)v; return (s32)(m >> n); }
    m = (u32)(0 - v);
    return (s32)(0 - (s32)(m >> n));
}
static s16 absv(s16 v) { if (v < 0) return (s16)(0 - v); return v; }
static u8 slen(const char *t) { u8 n; n = 0; while (t[n]) n++; return n; }

/* lap-local z of an absolute z (point to point: clamped to the end) */
static u16 local_z(u32 z) {
    if (T->kind == TK_TT) { if (z >= (u32)T->len) return (u16)(T->len - 1); return (u16)z; }
    while (z >= (u32)T->len) z -= T->len;
    return (u16)z;
}

/* advance a track position to local z (wraps at the lap) */
static void tp_seek(TPOS *p, u16 zl) {
    if (zl < p->segz) { p->seg = 0; p->segz = 0; }
    while (p->seg + 1 < T->n_segs && zl >= p->segz + T->seg_len[p->seg]) {
        p->segz = (u16)(p->segz + T->seg_len[p->seg]);
        p->seg++;
    }
}
static s8 tp_curve(const TPOS *p) { return T->seg_curve[p->seg]; }

/* curve of the next segment and how far away it starts */
static s8 tp_next(const TPOS *p, u16 zl, u16 *dist) {
    u8 n;
    *dist = (u16)(p->segz + T->seg_len[p->seg] - zl);
    n = (u8)(p->seg + 1);
    if (n >= T->n_segs) { if (T->kind == TK_TT) return 0; n = 0; }
    return T->seg_curve[n];
}

/* ---- the H-blank interrupt -------------------------------------------- */
void __interrupt hbl_isr(void) {
    u8 y;
    if (!raster_on) return;
    y = (u8)(R_RAS_Y + ras_adj);
    if (y < LINES) {
        R_SCR1_X = isr_x[y];
        R_SCR1_Y = isr_y[y];
        R_COL1 = isr_c1[y];
        R_COL2 = isr_c2[y];
        R_COL3 = isr_c3[y];
        if (y < isr_hz) BG_PAL = grad[(u8)(y + isr_goff)];
        else if (y == isr_hz) BG_PAL = isr_below;
    }
}

static void raster_start(void) {
    __asm(" di");
    HBL_INT = hbl_isr;
    R_T01MOD = (u8)(R_T01MOD & 0xFC);
    R_TREG0 = 1;
    R_INTET10 = (u8)((R_INTET10 & 0xF0) | RASTER_LEVEL);
    R_TRUN = (u8)(R_TRUN | 0x81);
    __asm(" ei");
}

/* ---- heights ------------------------------------------------------------ */
static s16 lerp_h(u16 i, u8 frac) {
    s16 a, d;
    u16 m, j;
    a = T->height[i];
    j = (u16)(i + 1);
    if (j >= T->n_h) { if (T->kind == TK_TT) return a; j = 0; }
    d = (s16)(T->height[j] - a);
    if (d >= 0) { m = (u16)((u16)d * frac / STEP); return (s16)(a + (s16)m); }
    m = (u16)((u16)(0 - d) * frac / STEP);
    return (s16)(a - (s16)m);
}

static s16 height_l(u16 zl) {
    u16 i;
    i = (u16)(zl / STEP);
    if (i >= T->n_h) return T->height[T->n_h - 1];
    return lerp_h(i, (u8)(zl - i * STEP));
}

/* ---- next frame's line tables ------------------------------------------ */
static void build_tables(u8 b) {
    u32 xu;
    s16 dx, sh, c, lim, y, clip, hcam, dh, hz_s, hrow, acc, step;
    u16 pb, hw, z, t, zl, segend, base;
    u8 k, l, si, hz, row;
    u16 ca, cb, ga, gb, c1, c2, c3;

    ca = T->road_a; cb = T->road_b; ga = T->ground_a; gb = T->ground_b;
    base = cam_local;
    hcam = height_l(local_z(camz + PLAYER_Z));
    hz_s = (s16)(HZ - (s16)sar32((s32)(height_l(local_z(camz + 900)) - hcam), 4));
    if (hz_s < HZ_MIN) hz_s = HZ_MIN;
    if (hz_s > HZ_MAX) hz_s = HZ_MAX;
    hz = (u8)hz_s;
    tab_hz[b] = hz;
    tab_goff[b] = (u8)(HZ + 8 - hz);

    for (l = 0; l < LINES; l++) {
        tab_x[b][l] = 0;
        tab_y[b][l] = (u8)(ROWB - l);
        tab_c1[b][l] = ca; tab_c2[b][l] = ga; tab_c3[b][l] = verge_a;
    }

    /* tilt: line l slides by tilt * (l - hz) / 32, built once a frame */
    if (tilt) {
        step = (s16)(tilt << 3);
        acc = (s16)Multiply32bit((s32)step, (s32)(0 - (s16)hz));
        for (l = 0; l < LINES; l++) {
            if (acc >= 0) sh_line[l] = (s8)((u16)acc >> 8);
            else sh_line[l] = (s8)(0 - (s8)((u16)(0 - acc) >> 8));
            acc = (s16)(acc + step);
        }
    }

    tp_seek(&ctp, base);
    si = ctp.seg;
    segend = (u16)(ctp.segz + T->seg_len[si] - base);
    xu = 0x800000UL; dx = 0;
    pb = (u16)(px + 512);
    clip = LINES;
    for (k = NFLOOR; k >= 1; k--) {
        z = z_of_r[k];
        if (z > ZFAR) z = ZFAR;
        /* segments ahead (curve) */
        while (z >= segend) {
            si++;
            if (si >= T->n_segs) {
                if (T->kind == TK_TT) { si = (u8)(T->n_segs - 1); segend = 0xFFFF; break; }
                si = 0;
            }
            segend = (u16)(segend + T->seg_len[si]);
        }
        dx = (s16)(dx + T->seg_curve[si]);
        xu += (u32)(s32)dx;
        /* height ahead */
        zl = (u16)(base + z);
        if (T->kind == TK_TT) {
            if ((u32)base + z >= (u32)T->len) zl = (u16)(T->len - 1);
        } else if ((u32)base + z >= (u32)T->len) zl = (u16)((u32)base + z - T->len);
        dh = (s16)(height_l(zl) - hcam);
        if (dh > 1000) dh = 1000;
        if (dh < -1000) dh = -1000;
        t = (u16)((u16)((u16)(dh + 1024) >> 2) * k) >> 6;
        y = (s16)(hz + 5 * (s16)k - (s16)t);
        hw = hw_of_r[k];
        sh = (s16)((u16)((u16)(pb * hw) >> 8) - (u16)(hw << 1));
        c = (s16)((s16)((u16)(xu >> 8) - 0x8000U) - sh);
        lim = (s16)(176 - hw - (hw >> 1));
        if (c > lim) c = lim;
        if (c < -lim) c = (s16)(0 - lim);
        samp_y[k] = y;
        samp_cx[k] = (s16)(80 + c);
        samp_clip[k] = clip;
        if (y < clip) {
            if ((zl >> 5) & 1) { c1 = ca; c2 = ga; c3 = verge_a; }
            else { c1 = cb; c2 = gb; c3 = verge_b; }
            if (T->kind != TK_TT && zl >= GRID_LINE - 16 && zl < GRID_LINE + 16) {
                if ((zl >> 3) & 1) { c1 = RGB(15, 15, 15); c3 = RGB(1, 1, 1); }
                else { c1 = RGB(1, 1, 1); c3 = RGB(15, 15, 15); }
            }
            row = (u8)(k - 1);
            hrow = y;
            if (hrow < 0) hrow = 0;
            if (tilt) {
                for (l = (u8)hrow; l < (u8)clip; l++) {
                    tab_x[b][l] = (u8)(48 - c - sh_line[l]);
                    tab_y[b][l] = (u8)(row - l);
                    tab_c1[b][l] = c1; tab_c2[b][l] = c2; tab_c3[b][l] = c3;
                }
            } else {
                for (l = (u8)hrow; l < (u8)clip; l++) {
                    tab_x[b][l] = (u8)(48 - c);
                    tab_y[b][l] = (u8)(row - l);
                    tab_c1[b][l] = c1; tab_c2[b][l] = c2; tab_c3[b][l] = c3;
                }
            }
            clip = hrow;
            if (clip <= 0) { k--; break; }
        }
    }
    for (; k >= 1; k--) { samp_y[k] = 1000; samp_clip[k] = 0; }

    for (l = TIME_Y0; l < TIME_Y0 + 8; l++) { tab_x[b][l] = 0; tab_y[b][l] = (u8)(MAP_TIME * 8 - TIME_Y0); }
    if (box_on)
        for (l = BOX_Y0; l < BOX_Y0 + 24; l++) { tab_x[b][l] = (u8)(0 - 20); tab_y[b][l] = (u8)(MAP_BOX * 8 - BOX_Y0); }
    for (l = HUD_Y0; l < LINES; l++) { tab_x[b][l] = 0; tab_y[b][l] = (u8)(MAP_HUD * 8 - HUD_Y0); }
}

static void flat_tables(void) {
    u8 b, l;
    for (b = 0; b < 2; b++) {
        for (l = 0; l < LINES; l++) {
            tab_x[b][l] = 0; tab_y[b][l] = 0;
            tab_c1[b][l] = RGB(1, 1, 3); tab_c2[b][l] = RGB(1, 1, 3); tab_c3[b][l] = RGB(1, 1, 3);
        }
        tab_hz[b] = HZ; tab_goff[b] = 8;
    }
}

/* ---- sprites ----------------------------------------------------------- */
static void put_spr(u8 slot, u16 tile, s16 x, s16 y, u8 pal, u8 flip) {
    SPR *s;
    s = &pend[slot];
    s->tile = tile;
    s->pal = pal;
    s->f = 0;
    if (x > -8 && x < 160 && y > -8 && y < 152) { s->f = F_ON; if (flip) s->f = (u8)(F_ON | F_FLIP); }
    if (slot >= SPR_WORLD && slot < SPR_LIGHTS && y > HUD_Y0 - 8) s->f = 0;    /* keep off the HUD bar */
    s->x = (u8)x;
    s->y = (u8)y;
}

/* straight to sprite RAM (front priority, H flip) */
static void apply_sprites(void) {
    u8 i;
    volatile u8 *p;
    for (i = 0; i < N_SPR; i++) {
        p = SPR_RAM + ((u16)i << 2);
        if (pend[i].f & F_ON) {
            p[0] = (u8)pend[i].tile;
            if (pend[i].f & F_FLIP) p[1] = (u8)(0x98 | (u8)(pend[i].tile >> 8));
            else p[1] = (u8)(0x18 | (u8)(pend[i].tile >> 8));
            p[2] = pend[i].x;
            p[3] = pend[i].y;
            SPR_COL[i] = pend[i].pal;
        } else p[1] = 0;
    }
}

static void sprites_off(void) {
    u8 i;
    for (i = 0; i < N_SPR; i++) pend[i].f = 0;
}

/* a tw x th block of tiles (a machine frame), bottom-centre at (x, y) */
static u8 place_block(u8 slot, u8 max, u16 first, u8 tw, u8 th, s16 x, s16 y, u8 pal, u8 flip) {
    u8 cx, cy, col, n;
    s16 x0, y0;
    n = 0;
    x0 = (s16)(x - (tw << 2));
    y0 = (s16)(y - (th << 3));
    for (cy = 0; cy < th; cy++)
        for (cx = 0; cx < tw; cx++) {
            if (n >= max) return n;
            col = cx;
            if (flip) col = (u8)(tw - 1 - cx);
            put_spr((u8)(slot + n), (u16)(first + cy * tw + col), (s16)(x0 + (cx << 3)), (s16)(y0 + (cy << 3)), pal, flip);
            n++;
        }
    return n;
}

/* ---- HUD text on plane 1 ----------------------------------------------- */
static u16 font_tile(char ch) {
    u8 i;
    const char *f;
    f = FONT_CHARS;
    for (i = 0; f[i]; i++) if (f[i] == ch) return (u16)(T_FONT0 + i);
    return T_BLACK;
}
static void put_text(u8 x, u8 y, const char *t, u8 pal) {
    u8 i;
    for (i = 0; t[i]; i++) PutTile(SCR_1_PLANE, pal, (u8)(x + i), y, font_tile(t[i]));
}
static void fmt_time(char *t, u16 fr) {
    u16 d;
    d = (u16)(fr / 6);
    t[0] = (char)('0' + (d / 600) % 10);
    t[1] = ':';
    t[2] = (char)('0' + (d / 100) % 6);
    t[3] = (char)('0' + (d / 10) % 10);
    t[4] = '.';
    t[5] = (char)('0' + d % 10);
    t[6] = 0;
}
static void fmt_delta(char *t, u16 a, u16 b, u8 *pal) {
    u16 d;
    if (a >= b) { d = (u16)(a - b); t[0] = '+'; *pal = PAL_BOXR; }
    else { d = (u16)(b - a); t[0] = '-'; *pal = PAL_BOXG; }
    d = (u16)(d / 6);
    if (d > 999) d = 999;
    t[1] = (char)('0' + d / 100);
    t[2] = (char)('0' + d / 10 % 10);
    t[3] = '.';
    t[4] = (char)('0' + d % 10);
    t[5] = 0;
    if (t[1] == '0') { t[1] = t[0]; t[0] = ' '; }
}

static void box_clear(void) {
    u8 i;
    for (i = 0; i < 15; i++) {
        PutTile(SCR_1_PLANE, PAL_BOX, i, MAP_BOX + 1, T_BLACK);
        PutTile(SCR_1_PLANE, PAL_BOX, i, MAP_BOX + 2, T_BLACK);
    }
}
static void box_line(u8 row, const char *t, u8 pal) {
    u8 n, i, x0;
    n = slen(t);
    if (n > 15) n = 15;
    x0 = (u8)((15 - n) >> 1);
    for (i = 0; i < n; i++) PutTile(SCR_1_PLANE, pal, (u8)(x0 + i), (u8)(MAP_BOX + 1 + row), font_tile(t[i]));
}
/* a message in the box for a while (overrides pace notes) */
static void box_msg(const char *a, const char *b, u8 pal_b, u8 frames) {
    box_clear();
    box_line(0, a, PAL_BOX);
    if (b) box_line(1, b, pal_b);
    box_t = frames;
    box_on = 1;
    box_note = 0xFF;
}

static void race_map(void) {
    u16 i;
    u16 *map;
    u8 x;
    map = SCROLL_PLANE_1;
    for (i = 0; i < 1024; i++) map[i] = (u16)(' ' | (PAL_TXT << 9));
    for (i = 0; i < ROAD_MAP_ROWS * 32; i++) map[i] = T->road_map[i];
    for (x = 0; x < 15; x++) {
        PutTile(SCR_1_PLANE, PAL_BOX, x, MAP_BOX, T_BLACK);
        PutTile(SCR_1_PLANE, PAL_BOX, x, MAP_BOX + 1, T_BLACK);
        PutTile(SCR_1_PLANE, PAL_BOX, x, MAP_BOX + 2, T_BLACK);
    }
    for (x = 0; x < 32; x++) {
        PutTile(SCR_1_PLANE, PAL_BOX, x, MAP_HUD, T_BLACK);
        PutTile(SCR_1_PLANE, PAL_BOX, x, MAP_HUD + 1, T_BLACK);
    }
    put_text(16, MAP_HUD, "KM/H", PAL_BOXW);
    last_speed_shown = 0xFFFF; last_gear_shown = 0xFF; last_tach_shown = 0xFF; prog_last = 0xFF;
}

static void hud_time(void) {
    char t[8];
    u8 i;
    fmt_time(t, race_fr);
    for (i = 0; i < 6; i++) PutTile(SCR_1_PLANE, PAL_TXT, (u8)(i + 1), MAP_TIME, (u16)(u8)t[i]);
}

static void hud_bar(void) {
    u8 lit, p, st, pal, gs;
    u16 v;
    char t[4];
    lit = (u8)((u32)rpm * 12 / M->redline);
    if (lit > 12) lit = 12;
    if (lit != last_tach_shown) {
        for (p = 0; p < 6; p++) {
            st = 0;
            if (lit > (u8)(p * 2)) st = (u8)(lit - p * 2);
            if (st > 2) st = 2;
            pal = PAL_TACH;
            if (p == 4) pal = PAL_TACH + 1;
            if (p == 5) pal = PAL_TACH + 2;
            PutTile(SCR_1_PLANE, pal, p, MAP_HUD, (u16)(T_TACH + p * 3 + st));
        }
        last_tach_shown = lit;
    }
    gs = gear;
    if (shifting) gs = (u8)(gs | 0x80);
    if (gs != last_gear_shown) {
        if (shifting) PutTile(SCR_1_PLANE, PAL_BOX, 7, MAP_HUD, font_tile('N'));
        else PutTile(SCR_1_PLANE, PAL_BOX, 7, MAP_HUD, font_tile((char)('1' + gear)));
        if (manual) PutTile(SCR_1_PLANE, PAL_BOXW, 9, MAP_HUD, font_tile('M'));
        else PutTile(SCR_1_PLANE, PAL_BOXW, 9, MAP_HUD, font_tile('A'));
        last_gear_shown = gs;
    }
    v = (u16)((u32)(u16)speed * 17U >> 9);
    if (SHOW_IDLE) { v = idle_last; if (v > 999) v = 999; }
    if (v != last_speed_shown) {
        t[0] = (char)('0' + v / 100 % 10);
        t[1] = (char)('0' + v / 10 % 10);
        t[2] = (char)('0' + v % 10);
        t[3] = 0;
        if (t[0] == '0') { t[0] = ' '; if (t[1] == '0') t[1] = ' '; }
        put_text(12, MAP_HUD, t, PAL_BOXW);
        last_speed_shown = v;
    }
}

/* clock row right side: progress (point to point) or lap and position */
static void hud_race_info(void) {
    char t[8];
    u8 p, k, n;
    if (T->kind == TK_TT) {
        if (camz + PLAYER_Z >= (u32)T->len) p = 48;
        else p = (u8)((camz + PLAYER_Z) * 48UL / T->len);
        if (p == prog_last) return;
        prog_last = p;
        for (k = 0; k < 6; k++) {
            n = 0;
            if (p > (u8)(k << 3)) n = (u8)(p - (k << 3));
            if (n > 8) n = 8;
            PutTile(SCR_1_PLANE, PAL_PROG, (u8)(8 + k), MAP_TIME, (u16)(T_PROG + n));
        }
        return;
    }
    if ((u8)(lap + (pos << 4)) == prog_last) return;
    prog_last = (u8)(lap + (pos << 4));
    k = (u8)(lap + 1);
    if (k > T->laps) k = T->laps;
    n = 0;
    t[n++] = 'L';
    if (k >= 10) { t[n++] = '1'; k = (u8)(k - 10); }
    t[n++] = (char)('0' + k);
    t[n++] = '/';
    k = T->laps;
    if (k >= 10) { t[n++] = '1'; k = (u8)(k - 10); }
    t[n++] = (char)('0' + k);
    while (n < 6) t[n++] = ' ';
    for (k = 0; k < 6; k++) PutTile(SCR_1_PLANE, PAL_TXT, (u8)(8 + k), MAP_TIME, (u16)(u8)t[k]);
    if (mode == MODE_RACE) {
        t[0] = 'P'; t[1] = (char)('0' + pos); t[2] = '/'; t[3] = (char)('1' + n_riv);
        for (k = 0; k < 4; k++) PutTile(SCR_1_PLANE, PAL_HI, (u8)(15 + k), MAP_TIME, (u16)(u8)t[k]);
    }
}

static const char * const note_words[5] = {"", "EASY ", "SHARP ", "HARD ", "HAIRPIN "};

static void draw_note(u8 code, u8 band) {
    char t[16];
    const char *w;
    u8 i, n, right, x0;
    box_clear();
    right = (u8)(code & 0x80);
    w = note_words[code & 7];
    n = 0;
    for (i = 0; w[i]; i++) t[n++] = w[i];
    if (right) { t[n++] = 'R'; t[n++] = 'I'; t[n++] = 'G'; t[n++] = 'H'; t[n++] = 'T'; }
    else { t[n++] = 'L'; t[n++] = 'E'; t[n++] = 'F'; t[n++] = 'T'; }
    t[n] = 0;
    x0 = (u8)((13 - n) >> 1);
    if (!right) x0 = (u8)(x0 + 2);
    put_text(x0, MAP_BOX + 1, t, PAL_BOX);
    x0 = 4;
    if (!right) x0 = 6;
    if (band == 1) put_text(x0, MAP_BOX + 2, "100 M", PAL_BOXW);
    if (band == 2) put_text(x0, MAP_BOX + 2, " 50 M", PAL_BOXW);
    if (right) {
        PutTile(SCR_1_PLANE, PAL_BOX, 13, MAP_BOX + 1, T_ARROW_R);
        PutTile(SCR_1_PLANE, PAL_BOX, 14, MAP_BOX + 1, (u16)(T_ARROW_R + 1));
        PutTile(SCR_1_PLANE, PAL_BOX, 13, MAP_BOX + 2, (u16)(T_ARROW_R + 2));
        PutTile(SCR_1_PLANE, PAL_BOX, 14, MAP_BOX + 2, (u16)(T_ARROW_R + 3));
    } else {
        PutTile(SCR_1_PLANE, PAL_BOX, 0, MAP_BOX + 1, T_ARROW_L);
        PutTile(SCR_1_PLANE, PAL_BOX, 1, MAP_BOX + 1, (u16)(T_ARROW_L + 1));
        PutTile(SCR_1_PLANE, PAL_BOX, 0, MAP_BOX + 2, (u16)(T_ARROW_L + 2));
        PutTile(SCR_1_PLANE, PAL_BOX, 1, MAP_BOX + 2, (u16)(T_ARROW_L + 3));
    }
}

/* the box: a timed message first, else the next pace note (road courses) */
static void box_update(void) {
    u32 carz;
    u16 d, m;
    u8 band, show;
    if (box_t) { box_t--; box_on = 1; return; }
    show = 0; band = 0;
    if (T->n_notes && notes_on && !T->jam) {
        carz = camz + PLAYER_Z;
        while (note_i < T->n_notes && (u32)T->note_z[note_i] + 60 < carz) note_i++;
        if (note_i < T->n_notes) {
            if ((u32)T->note_z[note_i] > carz) d = (u16)((u32)T->note_z[note_i] - carz);
            else d = 0;
            m = (u16)(d / 10);
            if (m >= 70 && m <= 100) { show = 1; band = 1; }
            if (m >= 35 && m <= 50) { show = (u8)(((race_fr >> 3) & 1) == 0); band = 2; }
            if (m < 20) { show = 1; band = 3; }
        }
        if (show && (note_i != box_note || band != box_band)) {
            draw_note(T->note_code[note_i], band);
            box_note = note_i; box_band = band;
        }
    }
    box_on = show;
}

/* ---- machine set-up ---------------------------------------------------- */
static void mach_setup(void) {
    u8 g;
    for (g = 0; g < M->n_gears; g++) {
        ratio_q[g] = (u16)((u32)M->gears[g] * M->redline * 256UL / (100UL * M->top));
        vmax[g] = (u16)((u32)M->top * 100UL / M->gears[g]);
    }
    hlim = (u16)(256UL * M->grip / 522);
    shift_up = (u16)((u32)M->redline * 15 / 16);
    shift_dn = (u16)((u32)M->redline * 7 / 16);
}

/* fastest speed a bend allows before the rear goes (bikes: before they run wide) */
static u16 bend_speed(s8 cv, s8 bank) {
    u8 a;
    u32 v, h;
    a = (u8)absv(cv);
    if (a == 0) return M->top;
    h = (u32)hlim + (u32)(absv(bank) << 1);
    v = h * 256UL / (u32)a;
    if (v > M->top) v = M->top;
    return (u16)v;
}

/* ---- physics ----------------------------------------------------------- */
static void gearbox(u8 a, u8 b, u8 press) {
    if (manual) {
        if ((press & J_UP) && gear + 1 < M->n_gears && !shifting) { gear++; shifting = SHIFT_T; }
        if ((press & J_DOWN) && gear > 0 && !shifting) { gear--; shifting = SHIFT_T >> 1; }
        return;
    }
    if (shifting) return;
    if (rpm >= shift_up && a && gear + 1 < M->n_gears) { gear++; shifting = SHIFT_T; }
    else if (gear > 0 && (rpm < shift_dn ||
             (b && (u16)((u32)(u16)speed * ratio_q[gear - 1] >> 8) < shift_up - (M->redline >> 4)))) {
        gear--; shifting = SHIFT_T >> 1;
    }
}

static void start_crash(void) {
    crash_t = 150;
    gsfx(SFX_HIT);
}

static void physics(u8 pad, u8 press) {
    s8 cv, bank;
    u8 acv, a, b, hand, sl, sr, counter, ri;
    u16 load, pull, over, edge, top, lim;
    s16 push, steerf, edge_s;
    u32 lp;

    if (!started) pad = 0;
    if (crash_t || cop_t) pad = 0;
    a = (u8)(pad & J_A);
    b = (u8)(pad & J_B);
    sl = (u8)(pad & J_LEFT);
    sr = (u8)(pad & J_RIGHT);
    hand = 0;
    tuck = 0;
    if (M->kind == MK_BIKE) {
        if (!manual && (pad & J_UP)) tuck = 1;
    } else if (manual) {
        if (a && b) { hand = 1; a = 0; b = 0; }
    } else if (pad & J_DOWN) hand = 1;
    gearbox(a, b, press);

    /* engine */
    rpm = (u16)((u32)(u16)speed * ratio_q[gear] >> 8);
    if (rpm < 1000) rpm = 1000;
    if (shifting) shifting--;
    else if (a) {
        ri = (u8)((u32)rpm * 16 / M->redline);
        if (ri > 15) ri = 15;
        pull = M->pull[gear][ri];
        speed = (s16)(speed + (s16)(((u16)M->acc * pull * 21U) >> 10));
    }
    if (!a) speed = (s16)(speed - (speed >> 10) - 1);
    if (b) speed = (s16)(speed - M->brake - (speed >> 8));
    if (hand) speed = (s16)(speed - (speed >> 7));
    top = M->top;
    if (tuck) top = (u16)(top + (top >> 5));
    if (drafting) top = (u16)(top + (top >> 4));
    lim = vmax[gear];
    if (gear + 1 == M->n_gears) lim = top;
    if ((u16)speed > lim) speed = (s16)(speed - (s16)(((u16)speed - lim) >> 4) - 1);
    if ((u16)speed > top) speed = (s16)(speed - (s16)(((u16)speed - top) >> 3) - 1);
    edge = T->width;
    if ((u16)absv(px) > edge + 12) {                              /* off the road */
        speed = (s16)(speed - (speed >> 7));
        if ((race_fr & 15) == 0 && speed > 600) gsfx(SFX_WALL);
    }
    if (speed < 0) speed = 0;
    if (crash_t) speed = (s16)(speed - (speed >> 4) - 8);
    if (cop_t) speed = (s16)(speed - (speed >> 3) - 20);
    if (speed < 0) speed = 0;
    rpm = (u16)((u32)(u16)speed * ratio_q[gear] >> 8);
    if (rpm < 1000) rpm = 1000;

    cv = tp_curve(&ptp);
    bank = T->seg_bank[ptp.seg];
    acv = (u8)absv(cv);
    lp = (u32)acv * (u16)speed >> 8;
    load = (u16)lp;
    counter = (u8)((cv > 0 && sl) || (cv < 0 && sr));
    push = (s16)sar32(Multiply32bit(Multiply32bit((s32)cv, (s32)speed), (s32)(256 + slip)), 20);
    if (bank) push = (s16)sar32(Multiply32bit((s32)push, (s32)(256 - (absv(bank) << 2))), 8);

    if (M->kind == MK_BIKE) {
        /* lean: the bars set a lean, the lean sets the turn */
        if (sl) lean = (s16)(lean - 7);
        if (sr) lean = (s16)(lean + 7);
        if (!sl && !sr) {
            if (lean > 6) lean = (s16)(lean - 6);
            else if (lean < -6) lean = (s16)(lean + 6);
            else lean = 0;
        }
        if (tuck) { if (lean > 60) lean = 60; if (lean < -60) lean = -60; }
        if (lean > 120) lean = 120;
        if (lean < -120) lean = -120;
        /* grip-limited: full lean holds about what a car's grip does */
        steerf = (s16)sar32(Multiply32bit((s32)lean, (s32)(hlim * 5U)), 13);
        px = (s16)(px + steerf - push);
        slip = 0;
    } else {
        over = 0;
        if (load > hlim + (u16)(absv(bank) << 1)) over = (u16)((load - hlim - (absv(bank) << 1)) << 3);
        if (hand) over = (u16)(over + 200);
        if (over > 255) over = 255;
        if (over > slip) slip = (u8)(slip + (((over - slip) * 5U) >> 6) + 1);
        else slip = (u8)(slip - (((slip - over) * 5U) >> 6));
        if (slip && over == 0) slip--;
        if (counter && slip > 3) slip = (u8)(slip - 3);
        speed = (s16)(speed - (slip >> 5));
        if (sl) px = (s16)(px - STEER);
        if (sr) px = (s16)(px + STEER);
        px = (s16)(px - push);
    }

    /* walls and barriers */
    edge_s = (s16)(edge + 40);
    if (px > edge_s || px < (s16)(0 - edge_s)) {
        if (px > 0) px = edge_s; else px = (s16)(0 - edge_s);
        if (M->kind == MK_BIKE) { if (!crash_t && speed > 1500) start_crash(); }
        else if (!crash_t && speed > 3500) start_crash();             /* into the barrier: boom */
        else if (speed > 800) { speed = (s16)(speed >> 1); gsfx(SFX_WALL); if (px > 0) px = (s16)(px - 30); else px = (s16)(px + 30); }
    }

    /* the tilt: banking on ovals, the bike's lean */
    if (M->kind == MK_BIKE) tilt = (s8)(0 - (s8)sar32(lean, 2));
    else tilt = (s8)(0 - bank);

    /* sprite frame */
    flip_me = 0;
    if (crash_t) {
        frame_me = 0;
    } else if (M->kind == MK_BIKE) {
        ri = (u8)((u16)absv(lean) / 30U);
        if (ri > 3) ri = 3;
        frame_me = ri;
        if (lean > 0) flip_me = 1;
    } else {
        frame_me = 0;
        if (slip > 64) { frame_me = 2; if (cv < 0) flip_me = 1; }
        else if (sl) frame_me = 1;
        else if (sr) { frame_me = 1; flip_me = 1; }
    }

    /* move */
    zfrac = (u16)(zfrac + (u16)speed + ((u16)speed >> 2) + ((u16)speed >> 4));
    camz += (u32)(zfrac >> 9);
    cam_local = (u16)(cam_local + (zfrac >> 9));
    if (T->kind != TK_TT && cam_local >= T->len) cam_local = (u16)(cam_local - T->len);
    if (T->kind == TK_TT && cam_local >= T->len) cam_local = (u16)(T->len - 1);
    zfrac = (u16)(zfrac & 511);
    tp_seek(&ptp, local_z(camz + PLAYER_Z));
    sky_x = (u16)(sky_x + (s16)sar32(Multiply32bit((s32)cv, (s32)speed), 7));

    if (crash_t) {
        crash_t--;
        if (crash_t == 30) { px = 0; lean = 0; }
    }
}

/* ---- rivals ------------------------------------------------------------- */
static void rivals_setup(void) {
    u8 i, s;
    s16 q;
    RIVAL *r;
    n_riv = 0;
    if (T->jam) {
        /* the traffic: three lanes, nose to tail, none in the bus lane */
        n_riv = MAX_CARS;
        for (i = 0; i < n_riv; i++) {
            r = &riv[i];
            r->tp.seg = 0; r->tp.segz = 0;
            r->lap = 0; r->done = 0; r->fin = 0; r->frame = 0; r->flip = 0; r->zf = 0; r->t0 = 0;
            r->pal = (u8)(1 + ((i & 1) << 1));
            s = (u8)(i % 3U);
            r->z = (u32)PLAYER_Z + 300UL + (u32)(i / 3U) * 200UL + (u32)s * 67UL;   /* nose to tail */
            /* lanes L1, L2, L3 at -W/4, W/4, 3W/4 - no arithmetic on s: an 8-bit
               2*s-1 would put L1 at +255 quarters, far off the road */
            q = (s16)(T->width >> 2);
            if (s == 0) r->px = (s16)(0 - q);
            else if (s == 1) r->px = q;
            else r->px = (s16)(q + q + q);
            r->want = r->px;
            r->speed = 0;
            r->top = 1200;
            tp_seek(&r->tp, local_z(r->z));
        }
        return;
    }
    if (mode != MODE_RACE) return;
    if (T->kind == TK_TT) n_riv = 5; else n_riv = MAX_RIV;
    for (i = 0; i < n_riv; i++) {
        r = &riv[i];
        r->tp.seg = 0; r->tp.segz = 0;
        r->speed = 0; r->lap = 0; r->done = 0; r->fin = 0; r->frame = 0; r->flip = 0; r->zf = 0;
        r->pal = (u8)(1 + ((i & 1) << 1));                          /* 1, 3, 1, 3 ... */
        if (T->kind == TK_TT) r->top = (u16)((u32)M->top * (246U + (u16)i * 3U) / 256U);
        else r->top = (u16)((u32)M->top * (230U + (u16)i * 3U) / 256U);
        if (T->kind == TK_TT) {
            r->t0 = (u16)((i + 1) * 600U);                            /* set off 10 s apart */
            r->z = (u32)PLAYER_Z + (u32)(i + 1) * 7600UL;           /* 10 s at their pace */
            r->speed = (s16)(M->top >> 1);
            r->px = 0;
        } else {
            s = (u8)(6 - i);                                         /* grid slot, you are 7 */
            r->t0 = 0;
            r->z = (u32)PLAYER_Z + (u32)(7 - s) * GRID_GAP;
            if (s & 1) r->px = (s16)(T->width >> 2); else r->px = (s16)(0 - (s16)(T->width >> 2));
        }
        r->want = r->px;
        tp_seek(&r->tp, local_z(r->z));
    }
}

/* how far ahead (signed, capped) another car is from you */
static s16 gap_to(u32 z) {
    u32 me;
    me = camz + PLAYER_Z;
    if (z >= me) { if (z - me > 30000UL) return 30000; return (s16)(z - me); }
    if (me - z > 30000UL) return -30000;
    return (s16)(0 - (s16)(me - z));
}

static void rivals_move(void) {
    u8 i, j, block;
    s16 hitw;
    RIVAL *r;
    u16 zl, d, tg, nx;
    s16 dz, dpx, line, gp;
    s8 cv, ncv;
    u32 fz;
    drafting = 0;
    hitw = 100;                                   /* car widths: 24 px is ~110 units */
    if (M->kind == MK_BIKE) hitw = 64;
    fz = (u32)GRID_LINE + (u32)T->laps * T->len;
    if (T->kind == TK_TT) fz = T->len;
    for (i = 0; i < n_riv; i++) {
        r = &riv[i];
        if (!started) continue;
        if (T->jam) {
            /* stop-start waves rolling back down the queue */
            u8 w;
            w = (u8)((race_fr >> 1) - (u16)(r->z >> 4));
            if (w & 0x80) w = (u8)~w;
            if (w < 50) tg = 0; else tg = (u16)((u16)(w - 50) * 9U);      /* 0 .. ~25 km/h */
            if ((u16)r->speed < tg) r->speed = (s16)(r->speed + 6);
            else if (r->speed > 0) r->speed = (s16)(r->speed - 24);
            if (r->speed < 0) r->speed = 0;
            r->frame = 0; r->flip = 0;
            r->zf = (u16)(r->zf + (u16)r->speed + ((u16)r->speed >> 2) + ((u16)r->speed >> 4));
            r->z += (u32)(r->zf >> 9);
            r->zf = (u16)(r->zf & 511);
            gp = gap_to(r->z);
            if (gp < -400) {
                /* gone behind you: rejoin at the back of its own lane's queue */
                u32 tail;
                tail = camz + PLAYER_Z;
                for (j = 0; j < n_riv; j++)
                    if (j != i && riv[j].px == r->px && riv[j].z > tail) tail = riv[j].z;
                r->z = tail + 190UL + (u32)(((u16)i * 37U) & 31U);
                r->speed = 0;
                continue;
            }
            dpx = (s16)(r->px - px);
            if (gp > -50 && gp < 60 && absv(dpx) < hitw && !crash_t) {
                if (M->kind == MK_BIKE && speed > r->speed + 1200 && gp > 0) start_crash();
                else {
                    if (gp > 0 && speed > r->speed) speed = r->speed;
                    if (dpx >= 0) px = (s16)(px - 6); else px = (s16)(px + 6);
                    if ((race_fr & 15) == 0) gsfx(SFX_BUMP);
                }
            }
            continue;
        }
        zl = local_z(r->z);
        tp_seek(&r->tp, zl);
        cv = tp_curve(&r->tp);
        tg = bend_speed(cv, T->seg_bank[r->tp.seg]);
        ncv = tp_next(&r->tp, zl, &d);
        if (d < 700) {
            nx = (u16)(bend_speed(ncv, 0) + (d >> 1));
            if (nx < tg) tg = nx;
        }
        tg = (u16)(tg - (tg >> 4));                  /* they take bends a little cautiously */
        if (tg > r->top) tg = r->top;
        gp = gap_to(r->z);
        if (T->kind != TK_TT) {                       /* a mild rubber band */
            if (gp > 1500) tg = (u16)(tg - (tg >> 5));
            if (gp < -1500) tg = (u16)(tg + (tg >> 5));
        }
        if (r->done) tg = (u16)(M->top >> 1);
        if ((u16)r->speed < tg) r->speed = (s16)(r->speed + (s16)(((u16)M->acc * 21U) >> 4));
        else if ((u16)r->speed > tg + 150) r->speed = (s16)(r->speed - (s16)M->brake - (r->speed >> 8));
        /* line: inside of the bend; step out to pass whoever is ahead */
        line = (s16)(cv * (s16)(T->width >> 4));
        block = 0;
        dz = (s16)(0 - gp);                          /* you, relative to this car */
        if (dz > 0 && dz < 400 && absv((s16)(px - r->px)) < 70 && speed < r->speed) block = 1;
        for (j = 0; j < n_riv; j++) {
            if (j == i) continue;
            if (riv[j].z > r->z && riv[j].z - r->z < 350 && absv((s16)(riv[j].px - r->px)) < 70 && riv[j].speed < r->speed) block = 1;
        }
        if (block) { if (r->want >= 0) r->want = (s16)(0 - (s16)(T->width >> 1)); else r->want = (s16)(T->width >> 1); }
        else if (absv((s16)(r->want - line)) > 20 && (race_fr & 63) == (u16)(i << 3)) r->want = line;
        if (r->px < r->want - 4) r->px = (s16)(r->px + 3);
        else if (r->px > r->want + 4) r->px = (s16)(r->px - 3);
        r->frame = 0;
        r->flip = (u8)(cv > 0);
        if (M->kind == MK_BIKE) { r->frame = (u8)((u16)absv(cv) / 3U); if (r->frame > 3) r->frame = 3; }
        else if (absv(cv) >= 4) r->frame = 1;
        r->zf = (u16)(r->zf + (u16)r->speed + ((u16)r->speed >> 2) + ((u16)r->speed >> 4));
        r->z += (u32)(r->zf >> 9);
        r->zf = (u16)(r->zf & 511);
        if (!r->done && r->z >= fz) { r->done = 1; r->fin = (u16)(race_fr + r->t0); }

        /* contact with you */
        dpx = (s16)(r->px - px);
        if (gp > -50 && gp < 60 && absv(dpx) < hitw && !crash_t) {
            if (M->kind == MK_BIKE && speed > r->speed + 1200 && gp > 0) start_crash();
            else {
                if (gp > 0 && speed > r->speed) speed = (s16)(r->speed - 150);
                if (gp <= 0 && r->speed > speed) r->speed = (s16)(speed - 150);
                if (dpx >= 0) { px = (s16)(px - 10); r->px = (s16)(r->px + 10); }
                else { px = (s16)(px + 10); r->px = (s16)(r->px - 10); }
                if ((race_fr & 7) == 0) gsfx(SFX_BUMP);
            }
        }
        /* the draft: tucked in behind, within 400 */
        if (gp > 60 && gp < 400 && absv(dpx) < 60) drafting = 1;
    }
}

static u8 my_position(void) {
    u8 i, p;
    u32 me;
    me = camz + PLAYER_Z;
    p = 1;
    if (T->jam) return 1;
    for (i = 0; i < n_riv; i++) {
        if (T->kind == TK_TT) {
            /* on the clock: who is quicker so far (their head start counts) */
            if (riv[i].done && riv[i].fin < race_fr) p++;
        } else if (riv[i].z > me) p++;
    }
    return p;
}

/* ---- ghost ------------------------------------------------------------- */
static void ghost_begin(void) {
    r_n = 0;
    r_fr0 = race_fr;
    r_lastz = camz + PLAYER_Z;
    gh_i = 0; gd_i = 0;
    gh_z = camz + PLAYER_Z; gd_z = gh_z;
    g_z0 = gh_z;
}

static void ghost_record(void) {
    u32 carz;
    u16 d;
    if (((race_fr - r_fr0) & ((1 << G_EVERY_SH) - 1)) != 0 || r_n >= G_MAX) return;
    carz = camz + PLAYER_Z;
    d = (u16)((u16)(carz - r_lastz) >> 1);
    if (d > 255) d = 255;
    r_dz[r_n] = (u8)d;
    r_px[r_n] = (s8)sar32(px, 2);
    r_lastz += (u32)(d << 1);
    r_n++;
}

/* a lap (circuit) or the course (road) just ended in time trial */
static void ghost_keep(u16 t) {
    u16 i;
    if (r_n == 0) return;
    if (g_n && g_trk == trk && g_mach == mach && t >= g_time) return;
    for (i = 0; i < r_n; i++) { g_dz[i] = r_dz[i]; g_px[i] = r_px[i]; }
    g_n = r_n; g_time = t; g_trk = trk; g_mach = mach;
    new_ghost = 1;
}

static u8 ghost_on(void) { return (u8)(mode == MODE_TT && g_n && g_trk == trk && g_mach == mach); }

/* where the ghost is now, in absolute z, and its px */
static u8 ghost_where(u32 *z, s16 *gx) {
    u16 i, f;
    s16 x0, x1;
    i = (u16)((race_fr - r_fr0) >> G_EVERY_SH);
    f = (u16)((race_fr - r_fr0) & ((1 << G_EVERY_SH) - 1));
    while (gh_i < i && gh_i < g_n) { gh_z += (u32)((u16)g_dz[gh_i] << 1); gh_i++; }
    if (i >= g_n) return 0;
    *z = gh_z + (u32)(((u16)g_dz[i] * f) >> (G_EVERY_SH - 1));
    x0 = 0;
    if (i > 0) x0 = (s16)(g_px[i - 1] * 4);
    x1 = (s16)(g_px[i] * 4);
    *gx = (s16)(x0 + (s16)sar32(Multiply32bit((s32)(x1 - x0), (s32)f), G_EVERY_SH));
    return 1;
}

/* the split: when did the ghost pass the point you're at now */
static void hud_split(void) {
    u32 carz;
    u16 tg, dz;
    u8 pal, i;
    char t[6];
    if (!ghost_on() || !started || (race_fr & 7)) return;
    carz = camz + PLAYER_Z;
    while (gd_i < g_n && gd_z + ((u16)g_dz[gd_i] << 1) <= carz) { gd_z += (u32)((u16)g_dz[gd_i] << 1); gd_i++; }
    if (gd_i >= g_n) tg = g_time;
    else {
        dz = (u16)((u16)g_dz[gd_i] << 1);
        tg = (u16)(gd_i << G_EVERY_SH);
        if (dz) tg = (u16)(tg + (u16)((u16)(carz - gd_z) << G_EVERY_SH) / dz);
    }
    fmt_delta(t, (u16)(race_fr - r_fr0), tg, &pal);
    if (pal == PAL_BOXR) pal = PAL_BEHIND; else pal = PAL_AHEAD;
    for (i = 0; i < 5; i++) PutTile(SCR_1_PLANE, pal, (u8)(14 + i), MAP_TIME, (u16)(u8)t[i]);
}

/* ---- the depth-sorted world: rivals + ghost merged with scenery -------- */
typedef struct { u16 dz; u8 who; } ACT;    /* who: rival index, or 0xFE ghost */
static ACT act[MAX_CARS + 1];
static u8 n_act;
static s16 ghost_x;

static void project(u16 dz, s16 lx, s16 *sx, s16 *sy, u8 *k_out) {
    u8 k;
    u16 hw;
    k = (u8)(16384U / dz);
    if (k > NFLOOR) k = NFLOOR;
    hw = hw_of_r[k];
    *sy = samp_y[k];
    *sx = (s16)(samp_cx[k] + (s16)((u16)((u32)(u16)(lx + 2048) * hw >> 8)) - (s16)(hw << 3));
    if (tilt && *sy >= 0 && *sy < LINES) *sx = (s16)(*sx + sh_line[*sy]);
    *k_out = k;
}

static u8 hidden(u8 k, s16 y) { return (u8)(y > samp_clip[k] + 2 || y > 150); }

static u8 draw_machine(u8 slot, u8 room, u16 dz, s16 lx, u8 frame, u8 flip, u8 pal) {
    s16 x, y;
    u8 k, n;
    if (dz < 165 || dz > 3300) return 0;
    project(dz, lx, &x, &y, &k);
    if (k < 6 || hidden(k, y)) return 0;
    if (k >= 58) return place_block(slot, room, (u16)(VEH_BASE + (u16)frame * M->tw * M->th), M->tw, M->th, x, y, pal, flip);
    if (k >= 30) n = 0; else if (k >= 14) n = 1; else n = 2;
    return place_block(slot, room, (u16)(VEH_BASE + M->far_tile[n]), M->far_w[n], M->far_h[n], x, y, pal, 0);
}

static u8 draw_object(u8 slot, u8 room, u16 dz, u16 j) {
    s16 x, y;
    u8 k, lod, p, kind, n;
    const PARTS *lp;
    const PART *pt;
    project(dz, T->obj_x[j], &x, &y, &k);
    if (hidden(k, y)) return 0;
    if (k >= 60) lod = 0; else if (k >= 30) lod = 1; else if (k >= 14) lod = 2; else lod = 3;
    kind = T->obj_kind[j];
    lp = &T->lods[kind * 4 + lod];
    n = 0;
    for (p = 0; p < lp->n && n < room; p++) {
        pt = &T->parts[lp->first + p];
        put_spr((u8)(slot + n), pt->tile, (s16)(x + pt->dx), (s16)(y + pt->dy), T->kind_pal[kind], 0);
        n++;
    }
    return n;
}

static void place_world(u8 slot0, u8 room) {
    u8 i, j, used;
    u16 jo, dz, lim;
    u32 off, wz, me;
    ACT tmp;
    s16 gx;
    u32 gz;

    /* actors in range, nearest first */
    n_act = 0;
    me = camz;
    for (i = 0; i < n_riv; i++)
        if (riv[i].z > me + 165 && riv[i].z < me + 3300) { act[n_act].dz = (u16)(riv[i].z - me); act[n_act].who = i; n_act++; }
    if (ghost_on() && started && !(race_fr & 1) && ghost_where(&gz, &gx) && gz > me + 165 && gz < me + 3300) {
        act[n_act].dz = (u16)(gz - me); act[n_act].who = 0xFE; ghost_x = gx; n_act++;
    }
    for (i = 1; i < n_act; i++)
        for (j = i; j > 0 && act[j].dz < act[j - 1].dz; j--) { tmp = act[j]; act[j] = act[j - 1]; act[j - 1] = tmp; }

    /* scenery (wrapping on circuits) merged by depth: obj_i/obj_base = the
       first object not yet passed, in absolute z */
    for (jo = 0; jo < 600; jo++) {
        if (obj_i >= T->n_objs) {
            if (T->kind == TK_TT) break;
            obj_i = 0; obj_base += T->len;
        }
        if (obj_base + T->obj_z[obj_i] >= camz + 170) break;
        obj_i++;
    }
    used = 0; i = 0;
    jo = obj_i; off = obj_base; lim = 0;
    while (used < room) {
        dz = 0xFFFF;
        if (jo >= T->n_objs && T->kind != TK_TT) { jo = 0; off += T->len; }
        if (jo < T->n_objs && lim < 120) {
            wz = off + T->obj_z[jo];
            if (wz < camz + 3300) dz = (u16)(wz - camz);
        }
        if (i < n_act && act[i].dz <= dz) {
            if (act[i].who == 0xFE)
                used = (u8)(used + draw_machine((u8)(slot0 + used), (u8)(room - used), act[i].dz, ghost_x, 0, 0, 0));
            else {
                RIVAL *r = &riv[act[i].who];
                used = (u8)(used + draw_machine((u8)(slot0 + used), (u8)(room - used), act[i].dz, r->px, r->frame, r->flip, r->pal));
            }
            i++;
            continue;
        }
        if (dz == 0xFFFF) break;
        used = (u8)(used + draw_object((u8)(slot0 + used), (u8)(room - used), dz, jo));
        jo++; lim++;
    }
    for (; used < room; used++) pend[slot0 + used].f = 0;
}

/* ---- loading ------------------------------------------------------------ */
static void load_common(void) {
    InstallTileSetAt(ui_tiles, N_UI * 8, UI_BASE);
    SetColors(SCR_1_PLANE, PAL_TXT, RGB(4, 4, 7), RGB(4, 4, 7), RGB(15, 15, 15));
    SetColors(SCR_1_PLANE, PAL_HI, RGB(4, 4, 7), RGB(4, 4, 7), RGB(15, 13, 3));
    SetColors(SCR_1_PLANE, PAL_BOX, RGB(1, 1, 2), RGB(15, 13, 2), RGB(15, 15, 15));
    SetColors(SCR_1_PLANE, PAL_BOXW, RGB(1, 1, 2), RGB(15, 15, 15), RGB(15, 15, 15));
    SetColors(SCR_1_PLANE, PAL_TACH, RGB(1, 1, 2), RGB(1, 4, 1), RGB(3, 14, 3));
    SetColors(SCR_1_PLANE, PAL_TACH + 1, RGB(1, 1, 2), RGB(4, 4, 1), RGB(15, 13, 2));
    SetColors(SCR_1_PLANE, PAL_TACH + 2, RGB(1, 1, 2), RGB(4, 1, 1), RGB(15, 3, 2));
    SetColors(SCR_1_PLANE, PAL_AHEAD, RGB(4, 4, 7), RGB(4, 4, 7), RGB(4, 15, 4));
    SetColors(SCR_1_PLANE, PAL_BEHIND, RGB(4, 4, 7), RGB(4, 4, 7), RGB(15, 5, 4));
    SetColors(SCR_1_PLANE, PAL_PROG, RGB(3, 3, 4), RGB(15, 13, 2), RGB(15, 15, 15));
    SetColors(SCR_1_PLANE, PAL_BOXG, RGB(1, 1, 2), RGB(4, 15, 4), RGB(4, 15, 4));
    SetColors(SCR_1_PLANE, PAL_BOXR, RGB(1, 1, 2), RGB(15, 5, 4), RGB(15, 5, 4));
    SetColors(SPRITE_PLANE, 1, rival_col[0][0], rival_col[0][1], rival_col[0][2]);
    SetColors(SPRITE_PLANE, 3, rival_col[1][0], rival_col[1][1], rival_col[1][2]);
}

static u16 lighten(u16 c) {
    u16 r, g, b;
    r = (u16)(c & 15); g = (u16)((c >> 4) & 15); b = (u16)((c >> 8) & 15);
    r = (u16)(r + 4); if (r > 15) r = 15;
    g = (u16)(g + 4); if (g > 15) g = 15;
    b = (u16)(b + 4); if (b > 15) b = 15;
    return (u16)(r | (g << 4) | (b << 8));
}

static void load_track(u8 t) {
    u16 i;
    u16 *map;
    trk = t;
    T = &tracks[t];
    __asm(" di");
    grad = T->grad;
    __asm(" ei");
    SetColors(SCR_1_PLANE, PAL_ROAD, T->road_a, T->ground_a, T->verge);
    verge_a = T->verge;
    verge_b = lighten(T->verge);
    if (T->disc == 1) verge_b = RGB(15, 15, 15);        /* red and white kerbs */
    InstallTileSetAt(T->road_tiles, (u16)T->n_road * 8, TILE_BASE);
    InstallTileSetAt(T->sky_tiles, (u16)T->n_sky * 8, SKY_BASE);
    map = SCROLL_PLANE_2;
    for (i = 0; i < 1024; i++) map[i] = 0;
    for (i = 0; i < 160; i++) map[i] = T->sky_map[i];
    SetColors(SCR_2_PLANE, 0, T->hz1, T->hz2, T->hz3);
    InstallTileSetAt(T->scen_tiles, (u16)T->n_scen * 8, SCEN_BASE);
    SetColors(SPRITE_PLANE, 2, T->pal2[0], T->pal2[1], T->pal2[2]);
    SetBackgroundColour(T->grad[0]);
}

static void load_mach(u8 m) {
    mach = m;
    M = &machs[m];
    InstallTileSetAt(M->tiles, (u16)M->n_tiles * 8, VEH_BASE);
    SetColors(SPRITE_PLANE, 0, M->col[0], M->col[1], M->col[2]);
}

static void reset_run(void) {
    camz = 0; zfrac = 0; cam_local = 0; speed = 0; px = 0; lean = 0; slip = 0; gear = 0; shifting = 0;
    rpm = 1000; sky_x = 0; frame_me = 0; flip_me = 0; tilt = 0; crash_t = 0; drafting = 0;
    started = 0; done = 0; cd_t = 0; race_fr = 0; lap = 0; pos = 8; last_pos = 0;
    lap_fr0 = 0; best_lap = 0xFFFF; last_lap = 0;
    note_i = 0; box_note = 0xFF; box_band = 0; box_on = 0; box_t = 0; obj_i = 0; obj_base = 0;
    ptp.seg = 0; ptp.segz = 0; ctp.seg = 0; ctp.segz = 0;
    bus_t = 0; cop_t = 0;
    tp_seek(&ptp, PLAYER_Z);
    mach_setup();
    rivals_setup();
    if (T->kind == TK_TT) { lap_next = 0xFFFFFFFFUL; fin_z = T->len; }
    else { lap_next = (u32)GRID_LINE + T->len; fin_z = (u32)GRID_LINE + (u32)T->laps * T->len; }
    ghost_begin();
    new_ghost = 0;
}

/* ======================================================================
 * Menus and records
 * ==================================================================== */
#define N_REC   5
#define NO_TIME 0xFFFF
typedef struct { u16 frames; u8 mach; char init[3]; } RECORD;
static RECORD rec[N_TRACKS][N_REC];
static u16 rec_lap[N_TRACKS];
static u8  rec_lap_m[N_TRACKS];
static char last_init[3];
static u8 cursor, redraw, timer, ini_pos, rec_slot, new_lap_rec;
static char ini[3];
static const u8 konami[10] = {J_UP, J_UP, J_DOWN, J_DOWN, J_LEFT, J_RIGHT, J_LEFT, J_RIGHT, J_B, J_A};
static u8 kpos, jpos;
/* defaults: race time to beat (sim: autopilot runs), 3 s apart */
static const u16 def_time[N_TRACKS] = {4200, 3480, 5640, 5100, 5640, 5520, 10800};
static const char def_init[N_REC][3] = {{'S','N','K'}, {'U','4','2'}, {'K','N','S'}, {'O','S','K'}, {'K','B','E'}};

static void records_init(void) {
    u8 t, i, j;
    for (t = 0; t < N_TRACKS; t++) {
        for (i = 0; i < N_REC; i++) {
            rec[t][i].frames = (u16)(def_time[t] + i * 180);
            rec[t][i].mach = tracks[t].disc;
            if (rec[t][i].mach >= N_MACH) rec[t][i].mach = 1;
            for (j = 0; j < 3; j++) rec[t][i].init[j] = def_init[i][j];
        }
        rec_lap[t] = NO_TIME; rec_lap_m[t] = 0;
    }
    last_init[0] = 'A'; last_init[1] = 'A'; last_init[2] = 'A';
}

static void cls(void) {
    u16 i;
    u16 *map;
    map = SCROLL_PLANE_1;
    for (i = 0; i < 1024; i++) map[i] = (u16)(' ' | (PAL_TXT << 9));
}
static void txt(u8 x, u8 y, const char *t, u8 pal) { PrintString(SCR_1_PLANE, pal, x, y, t); }
static void txtc(u8 y, const char *t, u8 pal) {
    u8 n;
    n = slen(t);
    if (n > 20) n = 20;
    txt((u8)((20 - n) >> 1), y, t, pal);
}
static void blankrow(u8 y) { txt(0, y, "                    ", PAL_TXT); }
static void time_str(char *t, u16 fr) {
    if (fr == NO_TIME) { t[0] = '-'; t[1] = ':'; t[2] = '-'; t[3] = '-'; t[4] = '.'; t[5] = '-'; t[6] = 0; }
    else fmt_time(t, fr);
}
static void bar(u8 x, u8 y, u8 n) {
    u8 i;
    for (i = 0; i < 8; i++) {
        if (i < n) PutTile(SCR_1_PLANE, PAL_TXT, (u8)(x + i), y, T_BAR);
        else PutTile(SCR_1_PLANE, PAL_TXT, (u8)(x + i), y, (u16)(T_BAR + 1));
    }
}

static void enter_attract(void);
static void enter_race(void);
static void lights_off(void) { u8 i; for (i = SPR_LIGHTS; i < N_SPR; i++) pend[i].f = 0; }

static void menu_mode(void) {
    below = RGB(1, 1, 3);
    flat_tables();
    cls();
    sprites_off();
    box_on = 0;
    tilt = 0;
}

static void go(u8 st) {
    state = st; cursor = 0; redraw = 1; timer = 0; game_snd = 0;
    if (st == ST_TITLE) enter_attract();
    else menu_mode();
}

/* tracks this machine may race: its own discipline, or all with the code */
static u8 track_ok(u8 t) {
    if (tracks[t].jam) return jam_open;
    return (u8)(open_all || tracks[t].disc == machs[mach].kind);
}
static u8 next_track(u8 t, u8 dir) {
    u8 i;
    for (i = 0; i < N_TRACKS; i++) {
        if (dir) { t++; if (t >= N_TRACKS) t = 0; }
        else { if (t == 0) t = N_TRACKS - 1; else t--; }
        if (track_ok(t)) return t;
    }
    return t;
}

/* machine previews: frame 0 of each into the scenery tiles */
static void load_previews(void) {
    u8 m;
    u16 at, n;
    at = SCEN_BASE;
    for (m = 0; m < N_MACH; m++) {
        n = (u16)(machs[m].tw * machs[m].th);
        InstallTileSetAt(machs[m].tiles, (u16)(n * 8), at);
        at = (u16)(at + n);
    }
    SetColors(SPRITE_PLANE, 2, machs[mach].col[0], machs[mach].col[1], machs[mach].col[2]);
}
static void preview_sprites(void) {
    u8 m, slot;
    u16 at;
    at = SCEN_BASE; slot = 0;
    for (m = 0; m < N_MACH; m++) {
        if (m == mach) slot = (u8)(slot + place_block(slot, 12, at, machs[m].tw, machs[m].th, (s16)(28 + m * 52), 56, 2, 0));
        else slot = (u8)(slot + place_block(slot, 12, at, machs[m].tw, machs[m].th, (s16)(28 + m * 52), 56, (u8)(1 + (m & 1) * 2), 0));
        at = (u16)(at + machs[m].tw * machs[m].th);
    }
}

static void draw_mach(void) {
    char t[20];
    u8 i, n;
    txtc(1, "SELECT MACHINE", PAL_TXT);
    blankrow(9);
    n = slen(machs[mach].name);
    t[0] = '<'; t[1] = ' ';
    for (i = 0; i < n; i++) t[2 + i] = machs[mach].name[i];
    t[2 + n] = ' '; t[3 + n] = '>'; t[4 + n] = 0;
    txtc(9, t, PAL_HI);
    txt(2, 11, "SPEED", PAL_TXT);  bar(10, 11, machs[mach].bars[0]);
    txt(2, 12, "ACCEL", PAL_TXT);  bar(10, 12, machs[mach].bars[1]);
    txt(2, 13, "GRIP", PAL_TXT);   bar(10, 13, machs[mach].bars[2]);
    blankrow(15);
    if (manual) txtc(15, "GEARS: MANUAL", PAL_HI); else txtc(15, "GEARS: AUTO", PAL_HI);
    txtc(17, "UP/DN GEARS  A: GO", PAL_TXT);
}

static void draw_track(void) {
    char t[22];
    u8 i, n;
    txtc(1, "SELECT TRACK", PAL_TXT);
    if (mode == MODE_TT) txtc(3, "TIME TRIAL", PAL_HI); else txtc(3, "RACE", PAL_HI);
    for (i = 7; i < 19; i++) blankrow(i);
    n = slen(T->name);
    t[0] = '<'; t[1] = ' ';
    for (i = 0; i < n; i++) t[2 + i] = T->name[i];
    t[2 + n] = ' '; t[3 + n] = '>'; t[4 + n] = 0;
    txtc(8, t, PAL_HI);
    txtc(10, T->sub, PAL_TXT);
    if (T->kind == TK_TT) txtc(12, "POINT TO POINT", PAL_TXT);
    else { t[0] = (char)('0' + T->laps / 10U); t[1] = (char)('0' + T->laps % 10U); t[2] = 0;
           if (t[0] == '0') { t[0] = t[1]; t[1] = 0; }
           txt(6, 12, t, PAL_TXT); txt(9, 12, "LAPS", PAL_TXT); }
    t[0] = 'B'; t[1] = 'E'; t[2] = 'S'; t[3] = 'T'; t[4] = ' ';
    time_str(t + 5, rec[trk][0].frames);
    txtc(13, t, PAL_TXT);
    if (T->n_notes && !T->jam) {
        if (notes_on) txtc(15, "PACE NOTES: ON", PAL_TXT); else txtc(15, "PACE NOTES: OFF", PAL_TXT);
    }
    if (T->jam) txtc(16, "KEEP OUT OF BUS LANE", PAL_HI);
    else if (T->disc != machs[mach].kind) txtc(16, "ANY MACHINE", PAL_HI);
    if (T->n_notes && !T->jam) txtc(18, "UP/DN NOTES  A: GO", PAL_TXT);
    else txtc(18, "A: RACE  B: BACK", PAL_TXT);
}

static void draw_result(void) {
    char t[22];
    u8 i;
    if (mode == MODE_RACE) {
        txtc(1, "RACE OVER", PAL_TXT);
        t[0] = 'P'; t[1] = (char)('0' + pos); t[2] = 0;
        txtc(3, t, PAL_HI);
    } else txtc(2, "TIME TRIAL", PAL_TXT);
    txtc(5, T->name, PAL_HI);
    txt(3, 7, "TIME", PAL_TXT);
    time_str(t, race_fr); txt(11, 7, t, PAL_HI);
    if (T->kind != TK_TT) { txt(3, 8, "BEST LAP", PAL_TXT); time_str(t, best_lap); txt(11, 8, t, PAL_TXT); }
    if (new_lap_rec) txtc(9, "LAP RECORD", PAL_HI);
    if (ini_pos < 3) {
        txtc(11, "NEW BEST TIME", PAL_HI);
        txt(4, 13, "ENTER", PAL_TXT);
        for (i = 0; i < 3; i++) {
            t[0] = ini[i]; t[1] = 0;
            if (i == ini_pos) txt((u8)(11 + i * 2), 13, t, PAL_HI); else txt((u8)(11 + i * 2), 13, t, PAL_TXT);
        }
        blankrow(16);
        txtc(16, "UP/DN  A: NEXT", PAL_TXT);
    } else {
        blankrow(11); blankrow(13);
        if (rec_slot < N_REC) txtc(11, "RECORD SAVED", PAL_HI);
        blankrow(16);
        txt(1, 16, "RETRY", PAL_TXT); txt(7, 16, "TRACKS", PAL_TXT); txt(14, 16, "TIMES", PAL_TXT);
        if (cursor == 0) txt(1, 16, "RETRY", PAL_HI);
        if (cursor == 1) txt(7, 16, "TRACKS", PAL_HI);
        if (cursor == 2) txt(14, 16, "TIMES", PAL_HI);
    }
    if (new_ghost) txtc(18, "NEW GHOST", PAL_HI);
}

static void draw_records(void) {
    char t[22];
    u8 i, j;
    RECORD *r;
    for (i = 0; i < 19; i++) blankrow(i);
    txtc(1, "BEST TIMES", PAL_TXT);
    txtc(2, T->name, PAL_HI);
    for (i = 0; i < N_REC; i++) {
        r = &rec[trk][i];
        t[0] = (char)('1' + i); t[1] = ' ';
        t[2] = r->init[0]; t[3] = r->init[1]; t[4] = r->init[2]; t[5] = ' ';
        time_str(t + 6, r->frames);
        t[12] = ' ';
        for (j = 0; j < 4; j++) t[13 + j] = machs[r->mach].short_name[j];
        t[17] = 0;
        if (i == 0) txt(1, (u8)(7 + (i << 1)), t, PAL_HI); else txt(1, (u8)(7 + (i << 1)), t, PAL_TXT);
    }
    if (T->kind != TK_TT) {
        txt(1, 17, "LAP", PAL_TXT); time_str(t, rec_lap[trk]); txt(7, 17, t, PAL_HI);
    }
    txtc(18, "< >: TRACK  B: BACK", PAL_TXT);
}

static void finish_run(void) {
    u8 i;
    rec_slot = N_REC;
    for (i = 0; i < N_REC; i++) if (race_fr < rec[trk][i].frames) { rec_slot = i; break; }
    for (i = 0; i < 3; i++) ini[i] = last_init[i];
    if (rec_slot < N_REC) ini_pos = 0; else ini_pos = 3;
    new_lap_rec = 0;
    if (T->kind != TK_TT && best_lap < rec_lap[trk]) { rec_lap[trk] = best_lap; rec_lap_m[trk] = mach; new_lap_rec = 1; }
    go(ST_RESULT);
}

static void store_record(void) {
    u8 i;
    for (i = N_REC - 1; i > rec_slot; i--) rec[trk][i] = rec[trk][i - 1];
    rec[trk][rec_slot].frames = race_fr;
    rec[trk][rec_slot].mach = mach;
    for (i = 0; i < 3; i++) { rec[trk][rec_slot].init[i] = ini[i]; last_init[i] = ini[i]; }
}

/* ---- the race ------------------------------------------------------------ */
static void enter_race(void) {
    sprites_off();
    load_track(trk);
    below = T->grad[159];
    load_mach(mach);
    SetColors(SPRITE_PLANE, 1, rival_col[0][0], rival_col[0][1], rival_col[0][2]);
    SetColors(SPRITE_PLANE, 3, rival_col[1][0], rival_col[1][1], rival_col[1][2]);
    race_map();
    reset_run();
    box_msg(T->name, T->sub, PAL_BOXW, 255);
    build_tables(0);
    build_tables(1);
    state = ST_RACE;
    game_snd = 1;
}

/* autopilot (attract mode and the sim): the rivals' brain driving you */
static u8 autopilot(void) {
    u8 pad;
    s8 cv, ncv;
    u16 target, d, v;
    s16 want, need, push;
    pad = 0;
    cv = tp_curve(&ptp);
    target = bend_speed(cv, T->seg_bank[ptp.seg]);
    ncv = tp_next(&ptp, local_z(camz + PLAYER_Z), &d);
    if (d < 700) { v = (u16)(bend_speed(ncv, 0) + (d >> 1)); if (v < target) target = v; }
    if (target > M->top) target = M->top;
    if ((u16)speed < target) pad = J_A;
    else if ((u16)speed > target + 150) pad = J_B;
    want = (s16)(cv * (s16)(T->width >> 4));
    {   /* pull out to pass */
        u8 i;
        s16 g;
        for (i = 0; i < n_riv; i++) {
            g = gap_to(riv[i].z);
            if (g > 0 && g < 450 && absv((s16)(riv[i].px - px)) < 110) {
                if (riv[i].px > 0) want = (s16)(0 - (s16)(T->width >> 1)); else want = (s16)(T->width >> 1);
            }
        }
    }
    if (M->kind == MK_BIKE) {
        /* the lean that holds the line against the push, plus a correction */
        push = (s16)sar32(Multiply32bit((s32)cv, (s32)speed), 12);
        if (T->seg_bank[ptp.seg]) push = (s16)sar32(Multiply32bit((s32)push, (s32)(256 - (absv(T->seg_bank[ptp.seg]) << 2))), 8);
        if (push >= 0) need = (s16)(((u32)push << 13) / (hlim * 5U));
        else need = (s16)(0 - (s16)(((u32)(0 - push) << 13) / (hlim * 5U)));
        need = (s16)(need + (s16)((want - px) >> 2));
        if (need > 110) need = 110;
        if (need < -110) need = -110;
        if (lean < need - 6) pad = (u8)(pad | J_RIGHT);
        if (lean > need + 6) pad = (u8)(pad | J_LEFT);
    } else {
        if (px < want - 20) pad = (u8)(pad | J_RIGHT);
        if (px > want + 20) pad = (u8)(pad | J_LEFT);
    }
    return pad;
}

static void place_me(void) {
    u8 n;
    if (crash_t > 40) {
        /* the explosion: burst, then flames and smoke */
        n = 0;
        if (crash_t < 120) n = 1;
        n = place_block(SPR_ME, 9, (u16)(VEH_BASE + M->boom + n * 9), 3, 3, 80, 136, 3, (u8)((crash_t >> 2) & 1));
    } else if (crash_t && (crash_t & 4)) n = 0;                       /* back on track, blinking */
    else n = place_block(SPR_ME, 9, (u16)(VEH_BASE + (u16)frame_me * M->tw * M->th), M->tw, M->th, 80, 134, 0, flip_me);
    for (; n < 9; n++) pend[SPR_ME + n].f = 0;
}

static void place_lights(void) {
    u8 k, lit;
    if (cop_t) {                                   /* red and blue, behind you */
        lights_off();
        if ((cop_t >> 3) & 1) {
            put_spr(SPR_LIGHTS, T_LIGHT_RED, 70, 104, 3, 0);
            put_spr((u8)(SPR_LIGHTS + 1), T_LIGHT_OFF, 82, 104, 1, 0);
        } else {
            put_spr(SPR_LIGHTS, T_LIGHT_OFF, 70, 104, 3, 0);
            put_spr((u8)(SPR_LIGHTS + 1), T_LIGHT_RED, 82, 104, 1, 0);
        }
        return;
    }
    if (T->kind == TK_TT || started || cd_t < 20) { lights_off(); return; }
    lit = (u8)(cd_t / CD_STEP);
    for (k = 0; k < 5; k++) {
        if (k < lit) put_spr((u8)(SPR_LIGHTS + k), T_LIGHT_RED, (s16)(56 + k * 10), 46, 3, 0);
        else put_spr((u8)(SPR_LIGHTS + k), T_LIGHT_OFF, (s16)(56 + k * 10), 46, 3, 0);
    }
}

/* the bus lane is the left quarter of the motorway. Linger and the cop
   pulls you over: a dead stop and 30 s on the clock */
static void bus_lane(void) {
    if (cop_t) {
        cop_t--;
        if (cop_t == 20) { px = 0; speed = 0; }
        return;
    }
    if (px < (s16)(0 - (s16)(T->width >> 1)) && speed > 300 && !crash_t) {
        bus_t++;
        if (bus_t == 1) box_msg("BUS LANE", "BUSES ONLY", PAL_BOXR, 90);
        if (bus_t >= BUS_T) {
            cop_t = 200;
            bus_t = 0;
            race_fr = (u16)(race_fr + 1800);
            box_msg("PULLED OVER", "+30 S FINE", PAL_BOXR, 200);
            gsfx(SFX_LOCK);
        }
    } else bus_t = 0;
}

static void race_frame(u8 pad, u8 press, u8 back) {
    char t[16];
    u16 lt;
    u8 pal;
    if (!started) {
        if (T->kind == TK_TT) {
            if (cd_t == 0) box_msg(T->name, "GO WHEN READY", PAL_BOXW, 120);
            cd_t++;
            if (cd_t >= 60 && (pad & J_A)) { started = 1; gsfx(SFX_GO); }
            if (cd_t > 200) cd_t = 200;
        } else {
            if (cd_t && cd_t % CD_STEP == 0U && cd_t <= CD_STEP * 5U) gsfx(SFX_LIGHT);
            cd_t++;
            if (cd_t >= CD_GO) { started = 1; gsfx(SFX_GO); box_t = 0; }
        }
        if (started) { lap_fr0 = 0; ghost_begin(); }
    }
    if (started && !done) race_fr++;
    physics(pad, press);
    rivals_move();
    if (T->jam && started && !done) bus_lane();
    if (started && !done && mode == MODE_TT) ghost_record();
    /* laps */
    if (!done && T->kind != TK_TT && camz + PLAYER_Z >= lap_next) {
        lt = (u16)(race_fr - lap_fr0);
        last_lap = lt;
        if (lt < best_lap) best_lap = lt;
        lap_fr0 = race_fr;
        lap++;
        lap_next += T->len;
        gsfx(SFX_LAP);
        fmt_time(t, lt);
        if (lap + 1 == T->laps) box_msg("FINAL LAP", t, PAL_BOXW, BOX_T);
        else if (lap < T->laps) {
            if (ghost_on() && g_time != NO_TIME) {
                char d[6];
                fmt_delta(d, lt, g_time, &pal);
                box_msg("LAP TIME", 0, PAL_BOXW, BOX_T);
                put_text(1, MAP_BOX + 2, t, PAL_BOXW);
                put_text(9, MAP_BOX + 2, d, pal);
            } else box_msg("LAP TIME", t, PAL_BOXW, BOX_T);
        }
        if (mode == MODE_TT) { ghost_keep(lt); ghost_begin(); }
    }
    if (!done && camz + PLAYER_Z >= fin_z) {
        done = 1; timer = 0;
        gsfx(SFX_FINISH);
        if (mode == MODE_TT && T->kind == TK_TT) ghost_keep(race_fr);
        pos = my_position();
        t[0] = 'P'; t[1] = (char)('0' + pos); t[2] = 0;
        if (mode == MODE_RACE) box_msg("FINISH", t, PAL_BOXW, 200); else box_msg("FINISH", 0, PAL_BOXW, 200);
    }
    if (!done) pos = my_position();
    box_update();
    build_tables(back);
    place_me();
    place_world(SPR_WORLD, N_WORLD);
    place_lights();
    hud_time();
    hud_race_info();
    hud_split();
    hud_bar();
}

/* ---- title: attract mode ------------------------------------------------- */
static u8 attract_n;
static void enter_attract(void) {
    u8 save;
    sprites_off();
    trk = (u8)(attract_n % (u16)(N_TRACKS - 1));       /* not the motorway */
    load_track(trk);
    below = T->grad[159];
    load_mach(T->disc);
    SetColors(SPRITE_PLANE, 1, rival_col[0][0], rival_col[0][1], rival_col[0][2]);
    SetColors(SPRITE_PLANE, 3, rival_col[1][0], rival_col[1][1], rival_col[1][2]);
    race_map();
    save = mode;
    mode = MODE_RACE;
    reset_run();
    mode = save;
    started = 1; cd_t = 255; box_t = 0;
    build_tables(0);
    build_tables(1);
}

static void title_text(void) {
    u8 n, s, i;
    const char *items[3];
    items[0] = "RACE"; items[1] = "TIME TRIAL"; items[2] = "BEST TIMES";
    s = SPR_LIGHTS - 22;
    /* 22 sprite slots of text above the lights */
    n = 0;
    {
        const char *a = "KNS RACING";
        for (i = 0; a[i] && n < 22; i++)
            if (a[i] != ' ') put_spr((u8)(s + n++), (u16)(u8)a[i], (s16)(40 + (i << 3)), 40, 3, 0);
        a = items[cursor];
        put_spr((u8)(s + n++), (u16)'>', (s16)(80 - ((slen(a) + 2) << 2)), 64, 3, 0);
        for (i = 0; a[i] && n < 22; i++)
            if (a[i] != ' ') put_spr((u8)(s + n++), (u16)(u8)a[i], (s16)(80 - ((slen(a) + 2) << 2) + ((i + 2) << 3)), 64, 3, 0);
        if (jam_open && n < 22) {
            a = "GRIDLOCK";
            for (i = 0; a[i] && n < 22; i++)
                put_spr((u8)(s + n++), (u16)(u8)a[i], (s16)(48 + (i << 3)), 90, 3, 0);
        }
        if (open_all) {
            a = "ALL OPEN";
            for (i = 0; a[i] && n < 22; i++)
                if (a[i] != ' ') put_spr((u8)(s + n++), (u16)(u8)a[i], (s16)(48 + (i << 3)), 78, 3, 0);
        }
    }
    for (; n < 22; n++) pend[s + n].f = 0;
}

static void attract_frame(u8 back) {
    race_fr++;
    physics(autopilot(), 0);
    rivals_move();
    box_update();
    build_tables(back);
    place_me();
    place_world(SPR_WORLD, (u8)(SPR_LIGHTS - 22 - SPR_WORLD));
    lights_off();
    title_text();
    hud_time();
    hud_race_info();
    hud_bar();
    if (race_fr > 1500 || (T->kind == TK_TT && camz + PLAYER_Z >= (u32)T->len)) {
        attract_n++;
        enter_attract();
    }
}

static void menu_input(u8 press) {
    if (press & (J_UP | J_DOWN | J_LEFT | J_RIGHT)) sfx(SFX_MOVE);
    if (press & (J_A | J_B)) sfx(SFX_OK);
    switch (state) {
    case ST_TITLE:
        if (press) {
            if (press == konami[kpos]) kpos++;
            else if (press == konami[0]) kpos = 1;
            else kpos = 0;
            if (kpos == 10) { kpos = 0; open_all = 1; sfx(SFX_FINISH); break; }
            if (press == J_DOWN) jpos++; else jpos = 0;
            if (jpos == 5) { jpos = 0; jam_open = 1; sfx(SFX_LOCK); }
        }
        if (press & J_DOWN) { cursor++; if (cursor > 2) cursor = 0; }
        if (press & J_UP) { if (cursor == 0) cursor = 2; else cursor--; }
        if (press & J_A) {
            if (cursor == 2) { trk = 0; go(ST_RECORDS); load_track(trk); }
            else { mode = cursor; go(ST_MACH); load_mach(mach); load_previews(); }
        }
        break;
    case ST_MACH:
        if (press & J_LEFT)  { if (mach == 0) mach = N_MACH - 1; else mach--; load_mach(mach); load_previews(); redraw = 1; }
        if (press & J_RIGHT) { mach++; if (mach >= N_MACH) mach = 0; load_mach(mach); load_previews(); redraw = 1; }
        if (press & (J_UP | J_DOWN)) { manual = (u8)(manual ^ 1); redraw = 1; }
        if (press & J_A) { if (!track_ok(trk)) trk = next_track(trk, 1); go(ST_TRACK); load_track(trk); }
        if (press & J_B) go(ST_TITLE);
        break;
    case ST_TRACK:
        if (press & J_LEFT)  { load_track(next_track(trk, 0)); redraw = 1; }
        if (press & J_RIGHT) { load_track(next_track(trk, 1)); redraw = 1; }
        if ((press & (J_UP | J_DOWN)) && T->n_notes && !T->jam) { notes_on = (u8)(notes_on ^ 1); redraw = 1; }
        if (press & J_A) enter_race();
        if (press & J_B) { go(ST_MACH); load_previews(); }
        break;
    case ST_RESULT:
        if (ini_pos < 3) {
            if (press & J_UP)   { ini[ini_pos]++; if (ini[ini_pos] > 'Z') ini[ini_pos] = 'A'; redraw = 1; }
            if (press & J_DOWN) { ini[ini_pos]--; if (ini[ini_pos] < 'A') ini[ini_pos] = 'Z'; redraw = 1; }
            if ((press & J_B) && ini_pos > 0) { ini_pos--; redraw = 1; }
            if (press & J_A) { ini_pos++; if (ini_pos == 3) store_record(); redraw = 1; }
        } else {
            if (press & J_LEFT)  { if (cursor == 0) cursor = 2; else cursor--; redraw = 1; }
            if (press & J_RIGHT) { cursor++; if (cursor > 2) cursor = 0; redraw = 1; }
            if (press & J_A) {
                if (cursor == 0) enter_race();
                else if (cursor == 1) { go(ST_TRACK); load_track(trk); }
                else go(ST_RECORDS);
            }
        }
        break;
    case ST_RECORDS:
        if (press & J_LEFT)  { if (trk == 0) trk = N_TRACKS - 1; else trk--; if (tracks[trk].jam && !jam_open) trk--; load_track(trk); redraw = 1; }
        if (press & J_RIGHT) { trk++; if (trk >= N_TRACKS || (tracks[trk].jam && !jam_open)) trk = 0; load_track(trk); redraw = 1; }
        if (press & J_B) go(ST_TITLE);
        break;
    }
}

static void menu_draw(void) {
    if (!redraw) return;
    redraw = 0;
    switch (state) {
    case ST_MACH:    draw_mach();    break;
    case ST_TRACK:   draw_track();   break;
    case ST_RESULT:  draw_result();  break;
    case ST_RECORDS: draw_records(); break;
    }
}

void main(void) {
    u8 pad, prev, press, vb, back;

    InitNGPC();
    SysSetSystemFont();
    ClearScreen(SCR_1_PLANE);
    ClearScreen(SCR_2_PLANE);
    load_common();
    sound_init();
    records_init();
    trk = 0; mach = 0; manual = 0; mode = MODE_RACE; open_all = 0; attract_n = 0; notes_on = 0;
    g_trk = 0xFF; g_mach = 0xFF;
    T = &tracks[0]; M = &machs[0];
    grad = tracks[0].grad;
    front = 0; ras_adj = 1; raster_on = 1;
    go(ST_TITLE);
    isr_x = tab_x[0]; isr_y = tab_y[0]; isr_c1 = tab_c1[0]; isr_c2 = tab_c2[0]; isr_c3 = tab_c3[0];
    isr_hz = tab_hz[0]; isr_goff = tab_goff[0];
    raster_start();

    prev = 0;
    WaitVsync();
    while (1) {
        front = (u8)(front ^ 1);
        isr_x = tab_x[front]; isr_y = tab_y[front];
        isr_c1 = tab_c1[front]; isr_c2 = tab_c2[front]; isr_c3 = tab_c3[front];
        isr_hz = tab_hz[front]; isr_goff = tab_goff[front];
        isr_below = below;
        R_SCR1_X = tab_x[front][0];
        R_SCR1_Y = tab_y[front][0];
        R_COL1 = tab_c1[front][0];
        R_COL2 = tab_c2[front][0];
        R_COL3 = tab_c3[front][0];
        BG_PAL = grad[isr_goff];
        R_SCR2_X = (u8)(sky_x >> 8);
        R_SCR2_Y = (u8)(40 - isr_hz);
        apply_sprites();
        sfx_flush();

        pad = JOYPAD;
        press = (u8)(pad & (u8)~prev);
        prev = pad;
        back = (u8)(front ^ 1);

        if (state == ST_RACE) {
            if (press & J_OPTION) { go(ST_TRACK); load_track(trk); }
            else {
                race_frame(pad, press, back);
                if (done) { timer++; if (timer > 150) finish_run(); }
            }
        } else if (state == ST_TITLE) {
            attract_frame(back);
            menu_input(press);
        } else {
            sky_x = (u16)(sky_x + 24);
            menu_input(press);
            menu_draw();
            if (state == ST_MACH) preview_sprites();
        }

        vb = VBCounter;
        idle_last = 0;
        while (VBCounter == vb) idle_last++;
    }
}
