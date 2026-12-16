/* sim-only: appended to main.c */
u8 dbg_state(void) { return state; }
u8 dbg_auto(void) { return autopilot(); }
u8 dbg_rasadj(void) { return ras_adj; }
u8 dbg_done(void) { return done; }
u8 dbg_started(void) { return started; }
u16 dbg_racefr(void) { return race_fr; }
u8 dbg_ini(void) { return ini_pos; }
u16 dbg_rpm(void) { return rpm; }
u8 dbg_gear(void) { return gear; }
u8 dbg_pos(void) { return pos; }
u8 dbg_crash(void) { return crash_t; }
u8 dbg_cop(void) { return cop_t; }
u16 dbg_bestlap(void) { return best_lap; }
s16 dbg_px(void) { return px; }
int dbg_verbose = 0;
void dbg_print(int f) {
    if (state == ST_RACE && dbg_verbose && (f % 60) == 0)
        printf("f%05d z%6lu/%u lap%u pos%u spd%5d g%u rpm%5u px%4d lean%4d slip%3u crash%u draft%u tilt%d riv0 %lu/%d\n", f,
               (unsigned long)(camz + PLAYER_Z), T->len, lap, pos, speed, gear + 1, rpm, px, lean, slip, crash_t, drafting, tilt,
               n_riv ? (unsigned long)riv[0].z : 0UL, n_riv ? riv[0].speed : 0);
}
void dbg_rivals(void) { u8 i; printf("  rivals:"); for (i = 0; i < n_riv; i++) printf(" %u:%s%.1f", i, riv[i].done ? "" : "~", (riv[i].done ? riv[i].fin : (u16)(race_fr + riv[i].t0)) / 60.0); printf("\n"); }
