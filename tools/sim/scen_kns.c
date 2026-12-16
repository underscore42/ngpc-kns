/* scenario: [KONAMI=1] MODE=0|1 MACH=n MAN=1 TRACK=n, autopilot race, print result.
   SHOTS=s1,s2 renders at race seconds; RANGE=a,b renders every 2nd frame; MENU=1 renders menus */
#include "shim/library.h"
#include <string.h>
extern u8 dbg_state(void); extern u8 dbg_auto(void); extern u16 dbg_racefr(void);
extern u8 dbg_pos(void); extern u8 dbg_crash(void); extern u16 dbg_bestlap(void); extern u8 dbg_started(void);
extern int dbg_verbose;
extern u8 dbg_cop(void); extern s16 dbg_px(void); static int cops, lastcop;
int scenario_end = 30000;
static int q[64], nq, qi, hold, gap, last_state = -1, phase, shots[32], nshots, crashes, lastcrash;
static int want_f[256], nw;
int scenario_frame(int f) { int i; for (i = 0; i < nw; i++) if (want_f[i] == f) return 1; return 0; }
static int env(const char *n, int d) { const char *e = getenv(n); return e ? atoi(e) : d; }
int script_pad(int f) {
    u8 st = dbg_state();
    int p = 0, i;
    dbg_verbose = getenv("VERBOSE") != 0;
    if (st != last_state) {
        last_state = st; nq = 0; qi = 0; gap = 10; hold = 0;
        if (env("MENU", 0) && nw < 250) want_f[nw++] = f + 8;
        if (st == 0 && phase == 0) {
            int k[10] = {J_UP,J_UP,J_DOWN,J_DOWN,J_LEFT,J_RIGHT,J_LEFT,J_RIGHT,J_B,J_A};
            gap = 120;
            if (env("KONAMI", 0)) for (i = 0; i < 10; i++) q[nq++] = k[i];
            if (env("JAM", 0)) for (i = 0; i < 6; i++) q[nq++] = J_DOWN;
            for (i = 0; i < env("MODE", 0); i++) q[nq++] = J_DOWN;
            q[nq++] = J_A; phase = 1;
            if (getenv("SHOTS")) { char b[256], *t; strcpy(b, getenv("SHOTS")); for (t = strtok(b, ","); t; t = strtok(0, ",")) shots[nshots++] = atoi(t); }
        }
        if (st == 1) { for (i = 0; i < env("MACH", 0); i++) q[nq++] = J_RIGHT; if (env("MAN", 0)) q[nq++] = J_DOWN; q[nq++] = J_A; }
        if (st == 2) { for (i = 0; i < env("TRACK", 0); i++) q[nq++] = J_RIGHT; if (env("NOTES", 0)) q[nq++] = J_UP; q[nq++] = J_A; }
        if (st == 4) {
            printf("RESULT mode %d mach %d track %d time %.2f s pos %u bestlap %.2f crashes %d cops %d\n", env("MODE",0), env("MACH",0), env("TRACK",0),
                   dbg_racefr() / 60.0, dbg_pos(), dbg_bestlap() == 0xFFFF ? 0 : dbg_bestlap() / 60.0, crashes, cops);
            { extern void dbg_rivals(void); dbg_rivals(); }
            if (!env("STAY", 0)) exit(0);
            scenario_end = f + 40;
        }
    }
    if (st == 3) {
        int t = dbg_racefr();
        static int cd;
        p = dbg_auto();
        if (env("BUS", 0) && t > 120 && t < 60 * env("BUS", 0)) { p &= ~(J_RIGHT | J_LEFT | J_B); p |= J_A; if (dbg_px() > -230) p |= J_LEFT; }
        if (env("DUMB", 0) && t > 60 && t < 60 * env("DUMB", 0)) p = J_A;
        if (!dbg_started()) { cd++; if (cd == 150 && nw < 250) want_f[nw++] = f + 1; }
        if (dbg_crash() && !lastcrash) crashes++;
        lastcrash = dbg_crash();
        if (dbg_cop() && !lastcop) cops++;
        if ((dbg_cop() == 190 || dbg_cop() == 182 || dbg_cop() == 120) && nw < 250) want_f[nw++] = f + 1;
        lastcop = dbg_cop();
        for (i = 0; i < nshots; i++) if (t == shots[i] * 60 && nw < 250) want_f[nw++] = f + 1;
        if (getenv("RANGE")) { int a = 0, b = 0; sscanf(getenv("RANGE"), "%d,%d", &a, &b);
            if (t >= a * 60 && t < b * 60 && (t & 1) == 0 && nw < 250) want_f[nw++] = f + 1; }
        return p;
    }
    if (gap > 0) { gap--; return 0; }
    if (qi < nq) { if (hold < 2) { hold++; return q[qi]; } hold = 0; qi++; gap = 5; }
    return 0;
}
