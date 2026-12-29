/* SPDX-License-Identifier: GPL-3.0-only */
/* SYNWAV's app on fm1-base.
 *   the 27 keys: 27 columns of the sky. Down: a shot goes up that column. Let go: it bursts where it is. Held: it goes over
 *   to the other's screen, and falls there (three units: the left half of the keys to the left one, the right half to the right). OCT+ send all that was eaten over, round the last key's column   OCT- four of it make one lost form again
  *   K1 ATTACK  K2 DECAY  K3 SUSTAIN  K4 RELEASE: the note's envelope, and the play with it (before a match)
 *   ALGO / PRESET the hue, any of 72; K2 K3 K4 move its spread, its saturation and its lightness (before a match)
 *   SELECT (before a match) the wave, 16 steps from one to the next   OCT the next one, or the one before, by itself   PLAY ready   SEL whoever is on the air (one more or two), the machine, or two machines   GLO the group
 *   HOME held (before a match) this firmware to another FM-1, over a USB cable (give.c) or the air (air.c)
 *   FX SPLIT (each unit voices its own side) / FULL (each unit, both)   SAVE keep   HOME leave a fight with the machine */
#include "fastmath.h"
#include "surge.c"
#include "matter.c"
#include "blow.c"
#include "sky.c"
#include "draw.c"
#include "look.c"
#include "give.c"

#define SET_MAGIC 0x4B4A5533u                    /* "KJU3": since 0.17 the wave is one of 64 places */
#define SET_MAGIC2 0x4B4A5532u                   /* "KJU2", 0.10 to 0.16: one of four, all else the same */
static struct { uint32_t magic; uint8_t mo, body[4], split : 4, al : 4 /* (spare zeros before 0.23) */, cpu, hue; } set;             /* (hue was a spare 0 before 0.7) */
static struct { uint32_t up, keys, btn, msg_until, talk, turn, home; uint8_t dirty, knob; uint32_t knob_t; char msg[2][20]; } ui;

/* ---- sound */
static float gain_now;
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float l[BLK], r[BLK], gain = (float)(int32_t)master_q12 / 4096.0f * 8300000.0f;
    uint32_t i, k, pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) { }
#ifndef PLAT_WEB
    if (plat_cpu_pct() > (bs_three ? 64u : 74u)) bs_tight = fm_maxf(bs_tight, bs_three ? 0.12f : 0.08f);                /* (before it is too late) */
#endif
    for (k = 0; k + BLK <= n; k += BLK) {
        bs_run(l, r);
        for (i = 0; i < BLK; i++) {
            gain_now += (gain - gain_now) * 0.004f;
            lr[2u * (k + i)] = (int32_t)(fm_clampf(l[i], -0.98f, 0.98f) * gain_now), lr[2u * (k + i) + 1u] = (int32_t)(fm_clampf(r[i], -0.98f, 0.98f) * gain_now);
        }
    }
}
void app_panic(void) { bs_init(); }
void app_overload(void) { bs_tight = 0.25f; }

/* ---- the radio */
static int net_send(const uint8_t *p, uint32_t n) { return plat_net_udp_send(KJ_PORT, 0xE04C4E4Bu, KJ_PORT, p, n); }     /* (Link's group: the platform joins it) */
static void net_rx(void *c, uint32_t ip, uint16_t port, const uint8_t *p, uint32_t n, int64_t at) { (void)c, (void)ip, (void)port, (void)at; kj_rx(p, n); }
static void give_rx(void *c, uint32_t ip, uint16_t port, const uint8_t *p, uint32_t n, int64_t at) { (void)c, (void)ip, (void)port, (void)at; ar_rx(p, n); }
static int give_tx(const uint8_t *p, uint32_t n) { return plat_net_udp_send(AR_PORT, 0xE04C4E4Bu, AR_PORT, p, n); }
static void paint(void);
void app_loop(void)
{
    if (!ui.up) return;
    if (gv.st) { gv_step(), paint(); return; }                                /* (no game meanwhile) */
    kj_poll(plat_ms());
    bs_split = K.linked && set.split;
    paint();
}

/* ---- settings */
static void my_body(void) { uint32_t i; F[0].mo = set.mo, F[0].al = set.al, F[0].hue = (uint8_t)(hue_i(set.hue) + 1u); for (i = 0; i < 4u; i++) F[0].body[i] = set.body[i]; }
void app_init(void)
{
    uint32_t i, ok;
    memset(&set, 0, sizeof set);
    ok = plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set;
    if (ok && set.magic == SET_MAGIC2 && set.mo < 4u) set.magic = SET_MAGIC, set.mo = (uint8_t)(MO_STEP * set.mo);
    ok = ok && set.magic == SET_MAGIC && set.mo < MO_N && set.split < 2u && set.al < AL_N && set.cpu < 3u && set.hue <= HUES;
    for (i = 0; i < 4u; i++) ok = ok && set.body[i] <= 100u;
    if (!ok) set.magic = SET_MAGIC, set.mo = MO_STEP * W_SINE, set.al = 0, set.body[0] = 40, set.body[1] = 50, set.body[2] = 50, set.body[3] = 45, set.split = 1, set.cpu = 0, set.hue = 0;
    bs_init();
}
void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 19u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 19u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1200u;
}
static char *num(char *d, uint32_t v)
{
    char t[12];
    int n = 0;
    while (*d) d++;
    do t[n++] = (char)('0' + v % 10u); while ((v /= 10u) && n < 11);
    while (n) *d++ = t[--n];
    *d = 0;
    return d;
}

/* ---- the panel */
static const char *const SPN[NSP] = {"SINE", "TRI", "SAW", "SQR"};
static const char *const BODY[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
static void talk(void) { if (plat_ms() - ui.talk > 700u) ui.talk = plat_ms(), k_emit(0, EV_TAP, 0, 0, 0); }
static struct { uint8_t on, key; float x, y, t; } pc_aim;           /* the lowest one: where a shot sent up now would meet it */
static void aim(void)
{
    const struct side *f = &F[0];
    float best = 8.0f, t;
    uint32_t i, k;
    pc_aim.on = 0;
    for (i = 0; i < NM; i++) if (f->m[i].on && f->m[i].y > best) {
        const struct ms *m = &f->m[i];
        for (k = 0; k < NS; k++) if (f->s[k].on == 1u && fm_fabsf(key_x(f->s[k].key) - m->x) < 16.0f && f->s[k].y > m->y - 8.0f) break;
        if (k < NS || (t = meet_t(m, shot_v(f))) < 0.05f) continue;           /* (one is on its way to it already) */
        if (m->y + m->vy * t < GO_Y + 6.0f) continue;                         /* (too high to be met: a shot up there goes over) */
        best = m->y, pc_aim.on = 1, pc_aim.t = t, pc_aim.x = m->x + m->vx * t, pc_aim.y = m->y + m->vy * t;
        pc_aim.key = (uint8_t)x_key(pc_aim.x);
    }
}
static int gv_can(void) { return gv.st == GV_MENU || gv.st == GV_OK || gv.st == GV_DONE || gv.st == GV_FAIL || gv.st == AG_ASK || gv.st == AT_OK || gv.st == AT_ROOM; }       /* PLAY does something */
static void give_input(void)                    /* PLAY goes on, HOME goes back, while nothing is being written */
{
    const uint32_t btn = plat_buttons(), down = btn & ~ui.btn;
    const int go = gv_can();
    uint32_t i;
    int e = 0;
    for (i = 0; i < NE; i++) { const int d = plat_enc((int)i); if (i == EN_SELECT) e = d; }
    if (gv.st == GV_MENU) gv.way = (uint8_t)((gv.way + GW_N + (e > 0 || (down >> B_OCTUP & 1u) ? 1u : 0u) - (e < 0 || (down >> B_OCTDN & 1u) ? 1u : 0u)) % GW_N);
    if (gv.st == GV_DONE && (down >> B_PLAY & 1u)) gv_close(); else if (down >> B_PLAY & 1u) gv_yes();
    if ((down >> B_HOME & 1u) && !gv_busy()) gv_close();
    ui.btn = btn, ui.keys = plat_keys();
    plat_glow(1), plat_leds((go && (plat_ms() >> 8 & 1u) ? 1u << B_PLAY : 0u) | (gv_busy() ? 0u : 1u << B_HOME), gv_busy() ? (1u << gv.pct * 27u / 100u) - 1u : 0u);
}
static void input(void)
{
    static const uint8_t KN[4] = {EN_K1, EN_K2, EN_K3, EN_K4};
#if PLAT_SMK37
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    uint64_t k37 = plat_keys37();
    uint32_t pads = plat_pads();
    /* Center 27 SMK-37 keys map 1:1 to the 27 sky columns; outer 10 keys & 16 RGB pads also fire sky columns */
    uint32_t keys = (uint32_t)((k37 >> 5) & ((1ull << NKEYS) - 1u));
    keys |= (uint32_t)(k37 & 0x1Fu);
    keys |= (uint32_t)(((k37 >> 32) & 0x1Fu) << 22);
    for (uint32_t p = 0; p < 16u; p++)
        if (pads >> p & 1u)
            keys |= 1u << WK[p];
#else
    uint32_t keys = plat_keys();
#endif
    uint32_t btn = plat_buttons(), down = btn & ~ui.btn, ch = keys ^ ui.keys, k, lit = btn, kl = keys, pick = K.phase == PH_PICK;
    int e, d;
    if (gv.st) { give_input(); return; }
#if PLAT_SMK37
    ui.home = 0; /* Viral FM-1 cable/OTA self-flasher disabled on SMK-37 for flash safety */
#else
    if (!pick || !(btn >> B_HOME & 1u)) ui.home = 0;
    else if (down >> B_HOME & 1u) ui.home = plat_ms() | 1u;
    else if (ui.home && plat_ms() - ui.home > 1200u) { ui.home = 0, F[0].ready = 0, gv_open(), ui.btn = btn; return; }
#endif
    aim();
    for (k = 0; k < NKEYS; k++) if (ch >> k & 1u) kj_key(0, k, keys >> k & 1u);
    if (!pick && (down >> B_OCTUP & 1u)) { if (F[0].store) kj_throw(0); else if (K.phase == PH_FIGHT) app_say("STORE", "EMPTY"); }
    if (!pick && (down >> B_OCTDN & 1u)) kj_grow(0);
    if ((d = plat_enc(EN_ALGO)) != 0) {           /* what bends the wave; heard while it is turned */
        if (pick && !F[0].ready) { set.al = (uint8_t)(((int32_t)set.al + d % (int32_t)AL_N + (int32_t)AL_N) % (int32_t)AL_N), ui.dirty = 1, my_body(); if (!F[0].env_g) ui.talk = 0, talk(); }
        else if (!pick) app_say("ALGORITHM", "AFTER");
    }
    if ((d = plat_enc(EN_PRESET)) != 0) {
        if (pick) set.hue = (uint8_t)((uint32_t)((int32_t)hue_i(set.hue) + d % (int32_t)HUES + (int32_t)HUES) % HUES + 1u), ui.dirty = 1, my_body();
        else app_say("COLOUR", "AFTER");
    }
    e = plat_enc(EN_SELECT);
    if (e && pick && !F[0].ready) {              /* a step to one side; the note it is heard by stays on while it is turned */
        set.mo = (uint8_t)((uint32_t)((int32_t)set.mo + e % (int32_t)MO_N + (int32_t)MO_N) % MO_N), ui.dirty = 1, my_body();
        if (!F[0].env_g && plat_ms() - ui.turn > 100u) ui.turn = plat_ms(), k_emit(0, EV_TAP, 1, 0, 0);
    }
    e = (int)(down >> B_OCTUP & 1u) - (int)(down >> B_OCTDN & 1u);
    if (e && pick && !F[0].ready) set.mo = (uint8_t)((e > 0 ? set.mo / MO_STEP + 1u : (set.mo + MO_N - 1u) / MO_STEP) * MO_STEP % MO_N), ui.dirty = 1, my_body(), ui.talk = 0, talk();
    for (k = 0; k < 4u; k++)
        if ((d = plat_enc(KN[k])) != 0 && pick) set.body[k] = (uint8_t)k_clamp((int32_t)set.body[k] + d * 3, 0, 100), ui.dirty = 1, ui.knob = (uint8_t)k, ui.knob_t = plat_ms() | 1u, my_body(), talk();
        else if (d) app_say(BODY[k], "AFTER");
    if (down >> B_PLAY & 1u) {
        if (pick) F[0].ready ^= 1u, K.tx_t = K.now - 1000u;
        if (pick && F[0].ready) k_emit(0, EV_SHOW, 0, 0, 0);
    }
    if ((down >> B_SEL & 1u) && pick) set.cpu = (uint8_t)((set.cpu + 1u) % 3u), kj_mode = set.cpu, F[0].ready = 0, ui.dirty = 1, app_say("AGAINST", set.cpu == 2u ? "2 MACHINES" : set.cpu ? "MACHINE" : "ON THE AIR");
    if (down >> B_FX & 1u) set.split ^= 1u, ui.dirty = 1, app_say("SOUND", set.split ? "SPLIT" : "FULL");
    if ((down >> B_GLO & 1u) && pick) {
        char t[4] = "";
        plat_wifi_set_group(plat_wifi_group() % 9 + 1), num(t, (uint32_t)plat_wifi_group()), app_say("GROUP", t);
    }
    if ((down >> B_HOME & 1u) && !K.linked && !pick) k_phase(PH_PICK);
    if (down >> B_SAVE & 1u) {
        int ok = plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0;
        if (ok) ui.dirty = 0;
        app_say("SAVE", ok ? "DONE" : "FAILED");
    }
    ui.keys = keys, ui.btn = btn;
    if (K.phase == PH_FIGHT && pc_aim.on && (plat_ms() >> 7 & 1u)) kl ^= 1u << pc_aim.key;             /* the column to send one up now */
    kl &= (1u << NKEYS) - 1u;
    if (F[0].ready && pick && (plat_ms() >> 8 & 1u)) lit |= 1u << B_PLAY;
    if (pick && !F[0].ready) lit |= 1u << B_PLAY;
    if (K.phase == PH_FIGHT && F[0].store >= 3u) lit |= 1u << B_OCTUP;
    if (K.phase == PH_FIGHT && F[0].store >= GROW_COST && F[0].alive != 63u) lit |= 1u << B_OCTDN;
    if (set.split) lit |= 1u << B_FX;
    if (!set.cpu) lit |= 1u << B_SEL;
    if (ui.dirty) lit |= 1u << B_SAVE;
    plat_glow(1), plat_leds(lit, kl);
#if PLAT_SMK37
    for (uint32_t p = 0; p < 16u; p++) {
        uint32_t m = 1u << WK[p];
        uint32_t rgb = 0x101824u;
        if (K.phase == PH_FIGHT && pc_aim.on && WK[p] == pc_aim.key && (plat_ms() >> 7 & 1u))
            rgb = 0xFF3810u;
        else if (keys & m)
            rgb = 0x40F8FFu;
        else if (kl & m)
            rgb = 0xFF9020u;
        plat_pad_rgb((int)p, rgb);
    }
#endif
}
void app_input_only(void) { input(); }
void app_frame(void) { input(); }

/* ---- the picture, a strip each pass of the main loop; what it shows is taken once, at the first */
static struct {
    float t, lvl, turn, env; uint32_t now, ph_t; struct side f; uint32_t foe_hit[NP][6], bar_t[NP];
    float mo[NP];                                /* each side's wave, 0..4, on its way to what it is */
    struct { uint8_t n, alive, chg, key, col, wins, ready, aim; } s[NP];     /* each side as it stands; aim: its last column comes here */
    uint8_t me, n, phase, linked, say, last, split; int8_t bat; char left[4], foe[16], hsl[16];
} pc;
static struct { uint32_t key[NP]; uint8_t hue[NP]; uint16_t sw[HUES]; } co;    /* the colours now, and the circle as my knobs make it */
static uint32_t pc_y = 240u, pc_ms;
static float wob(float a) { return fm_sin_turns(a - fm_floorf(a)); }
static float stair(float a, float n) { return fm_floorf(a * n + 0.5f) / n; }
/* a wave is one form and one way to move: SINE discs, drifting; TRI triangles, in a swell; SAW diamonds, a lattice that
 * breathes; SQR squares, in steps. How loud it is now (lvl) opens every one of them. Between two waves each thing lies between
 * where the one and where the other would have it */
/* whose it is, by colour: the seat, the same on every screen. The lowest keeps the hue it chose */
static uint32_t kind(float mo) { return (uint32_t)(int32_t)(mo * 64.0f) & 255u; }
static void mat(float mo, float x, float y, float r, float s, uint32_t pal)      /* (a triangle's middle is low, and it is small for its r) */
{
    const float tri = fm_maxf(0.0f, 1.0f - fm_fabsf(mo - (float)W_TRI));
    form(x, y + 0.2f * r * tri, r * (1.0f + 0.25f * tri), s, pal, kind(mo));
}
/* before a match: the material by itself, and what the four knobs do to it. Its i-th thing, in wave w: where, how large; back: its run */
static const uint8_t PN[4] = {6, 6, 18, 16};
static uint32_t pick_at(uint32_t w, uint32_t i, float m, float t, float *q)
{
    static const int8_t Q[6][3] = {{-14, 8, 40}, {31, 20, 27}, {18, -25, 21}, {-38, -31, 14}, {51, -14, 10}, {-51, 40, 8}};
    const float z = 0.68f, hold = 0.5f, tone = 0.4f, ch = 0.22f, cx = 120.0f, cy = 90.0f;
    uint32_t k = 0;
    if (w == W_SINE) {
        float a = (float)(int32_t)i * 0.37f, o = 1.0f + 0.55f * m - 0.16f * hold, l = 2.0f + 13.0f * ch;
        q[0] = cx + z * o * (float)Q[i][0] + l * wob(t * 0.21f + a), q[1] = cy + z * o * (float)Q[i][1] + l * wob(t * 0.16f + a * 1.7f), q[2] = z * (float)Q[i][2] * (1.0f + 0.09f * wob(t * 0.33f + a * 2.3f));
        return i;
    }
    if (w == W_TRI) {                            /* a pile of them, base on tip */
        for (; i > k; k++) i -= k + 1u;
        {
            float a = (float)(int32_t)(k * 2u + i), v = wob(t * 0.42f - a * 0.13f);
            q[0] = cx + ((float)(int32_t)i - 0.5f * (float)(int32_t)k) * (37.0f + 6.0f * m), q[1] = cy - 25.0f + (float)(int32_t)k * (28.0f + 4.0f * m) + (1.5f + 5.0f * m) * v, q[2] = 20.0f + 4.0f * m + 1.5f * v;
        }
        return k + i;
    }
    if (w == W_SAW) {
        for (; i >= 4u - (k & 1u); k++) i -= 4u - (k & 1u);
        {
            float x = ((float)(int32_t)i - (k & 1u ? 1.0f : 1.5f)) * 42.0f, y = ((float)(int32_t)k - 2.0f) * 21.0f, d = fm_sqrtf(x * x + y * y) * 0.012f;
            float v = wob(t * 0.36f - d * (0.5f + 1.6f * tone)), j = 9.0f * ch;
            q[0] = cx + z * x + j * wob((float)(int32_t)(k * 5u + i) * 0.31f + t * 0.19f), q[1] = cy + z * y + j * wob((float)(int32_t)(k * 3u + i) * 0.23f + t * 0.17f), q[2] = z * (12.0f + 4.5f * hold + (5.0f + 5.0f * m) * v);
        }
        return k * 3u + i;
    }
    k = i >> 2, i &= 3u;
    {
        float n = (float)(int32_t)(k * 4u + i), v = stair(0.5f + 0.5f * wob(stair(t * 0.5f, 8.0f) + (float)(int32_t)i * (0.09f + 0.22f * tone) + (float)(int32_t)k * 0.17f), 4.0f), j = stair(ch * wob(n * 0.618f + stair(t * 0.25f, 2.0f) * 0.31f), 3.0f) * 14.0f;
        q[0] = cx + z * ((float)(int32_t)i - 1.5f) * 33.0f + (k & 1u ? j : 0.0f), q[1] = cy + z * ((float)(int32_t)k - 1.5f) * 33.0f + (k & 1u ? 0.0f : j), q[2] = z * (5.0f + 3.0f * hold + 10.0f * v * (0.75f + 0.5f * m));
    }
    return k * 3u + i;
}
/* which becomes which, the nearest (worked out once, for the least way in all). X: one more than the other wave has: there it
 * lies in the one named, at nothing, and grows out of it */
#define X 128u
static const uint8_t PAIR[4][18][2] = {
    {{0, 4}, {1, 5}, {2, 0}, {3, 1}, {4, 2}, {5, 3}},
    {{0, 5}, {X | 0, 1}, {X | 0, 2}, {1, 8}, {X | 1, 4}, {X | 1, 0}, {2, 9}, {X | 2, 6}, {X | 2, 3}, {3, 14}, {X | 3, 11}, {X | 3, 7}, {4, 15}, {X | 4, 16}, {X | 4, 12}, {5, 17}, {X | 5, 13}, {X | 5, 10}},
    {{0, 0}, {1, 1}, {2, 2}, {3, 3}, {4, 4}, {5, 5}, {6, 7}, {7, X | 4}, {8, 9}, {9, 6}, {10, X | 7}, {11, 8}, {12, 10}, {13, 11}, {14, 12}, {15, 13}, {16, 14}, {17, 15}},
    {{0, X | 3}, {1, X | 3}, {2, X | 2}, {3, X | 4}, {4, 3}, {5, X | 0}, {6, 2}, {7, 4}, {8, X | 5}, {9, 0}, {10, 1}, {11, X | 4}, {12, 5}, {13, X | 5}, {14, X | 1}, {15, X | 1}}};
#undef X
static void put_pick(void)
{
    const float m = fm_maxf(pc.lvl, 1.3f * pc.env), t = pc.turn;                 /* it opens with the note */
    const struct morph mo = mo_at(pc.mo[0]);
    const uint32_t n = mo.t > 0.0f && PN[mo.b] > PN[mo.a] ? PN[mo.b] : PN[mo.a];
    float q[3], g[3], key[18];
    uint8_t in[18];
    uint32_t i, j, v, w;
    if (mo.t <= 0.0f) {
        for (i = 0; i < n; i++) fb_var = (uint8_t)pick_at(mo.a, i, m, t, q), form(q[0], q[1], q[2], 1.0f, pc.me, mo.a << 6);
        return;
    }
    for (i = 0; i < n; i++) {                    /* what lies in front goes over from the one's order to the other's */
        const uint8_t *p = PAIR[mo.a][i];
        const float a = ((float)(p[0] & 127) + (p[0] >> 7 ? 0.5f : 0.0f)) / (float)PN[mo.a], b = ((float)(p[1] & 127) + (p[1] >> 7 ? 0.5f : 0.0f)) / (float)PN[mo.b], k = sx_mix(a, b, mo.t);
        for (j = i; j && key[j - 1u] > k; j--) key[j] = key[j - 1u], in[j] = in[j - 1u];
        key[j] = k, in[j] = (uint8_t)i;
    }
    for (j = 0; j < n; j++) {
        const uint8_t *p = PAIR[mo.a][in[j]];
        v = pick_at(mo.a, p[0] & 127u, m, t, q), w = pick_at(mo.b, p[1] & 127u, m, t, g);
        if (p[0] >> 7) q[2] = 0.0f;
        if (p[1] >> 7) g[2] = 0.0f;
        fb_var = (uint8_t)(mo.t * (float)(int32_t)n > (float)(int32_t)in[j] + 0.5f ? w : v);     /* (its run changes one thing at a time) */
        form(sx_mix(q[0], g[0], mo.t), sx_mix(q[1], g[1], mo.t), sx_mix(q[2], g[2], mo.t), 1.0f, pc.me, kind(pc.mo[0]));
    }
}
/* the ground's i-th in wave w: how far off its place, how large; and the small one in the gap after it: how high, how large */
static void ground_at(uint32_t w, float a, uint32_t odd, float m, float t, float *q)
{
    q[0] = q[1] = q[4] = 0.0f, q[3] = 19.0f;
    if (w == W_SINE) q[0] = 3.0f * wob(t * 0.13f + a * 0.29f), q[1] = 3.0f * wob(t * 0.19f + a * 0.61f), q[2] = 21.0f + (3.5f + 2.5f * m) * wob(a * 0.37f + t * 0.17f);
    else if (w == W_TRI) q[1] = (2.0f + 6.0f * m) * wob(t * 0.36f - a * 0.17f), q[2] = 20.5f + 2.5f * m;
    else if (w == W_SAW) q[1] = odd ? 2.0f : -2.0f, q[2] = 23.0f + 2.5f * wob(t * 0.31f + a * 0.5f), q[3] = 19.0f + 5.0f * m, q[4] = 8.0f + 3.5f * m;
    else q[1] = 5.0f * stair(wob(stair(t * 0.5f, 8.0f) + a * 0.34f), 2.0f), q[2] = 19.0f, q[3] = 21.0f + 9.0f * stair(m, 3.0f), q[4] = 8.0f + 3.0f * stair(wob(a * 0.27f + stair(t, 8.0f)), 2.0f);
}
static void put_sky(void)
{
    const struct side *f = &pc.f;
    const float z = 0.9f, ch = 0.2f, m = pc.lvl, t = pc.turn;
    const struct morph mo = mo_at(pc.mo[0]);
    uint32_t i, j;
    int lost = pc.phase == PH_KO && pc.last < EVEN && pc.last != pc.me;
    float sh = bs_shake > 0.02f ? bs_shake * 4.0f : 0.0f, sx = sh * wob(pc.t * 13.0f), sy = sh * wob(pc.t * 17.0f);
    for (i = 0; i < 6u; i++) {                   /* the ground: six of one form in a row, and in the gaps small ones that the sound lifts */
        uint32_t on = f->alive >> i & 1u;
        float a = (float)(int32_t)i, x = cell_x(i) + sx, y = 212.0f + sy, r, s = 1.0f, u, up, r2, q[5], g[5];
        ground_at(mo.a, a, i & 1u, m, t, q);
        if (mo.t > 0.0f) for (ground_at(mo.b, a, i & 1u, m, t, g), j = 0; j < 5u; j++) q[j] = sx_mix(q[j], g[j], mo.t);
        x += q[0], y += q[1], r = q[2], up = q[3], r2 = q[4];
        y += 5.0f * ch * wob(t * 0.27f + a * 0.73f), r *= z;
        if (!on) { u = f->lost_t[i] ? (float)(int32_t)(pc.now - f->lost_t[i]) / 1100.0f : 1.0f; if (u >= 1.0f) continue; s = 1.0f - u; }
        else if (f->grow_t[i] && (u = (float)(int32_t)(pc.now - f->grow_t[i]) / 600.0f) < 1.0f) r *= u * (2.0f - u) * (1.0f + 0.2f * wob(u * 0.5f)), r2 *= u;
        if (lost) s = fm_minf(s, fm_clampf(1.0f - ((float)(int32_t)pc.ph_t - 120.0f * a) / 1800.0f, 0.0f, 1.0f));
        fb_var = (uint8_t)i;
        mat(pc.mo[0], x, y, r, s, pc.me);
        fb_var = (uint8_t)(i + 2u);
        if (on && s > 0.7f && r2 > 0.0f && f->alive >> (i + 1u) & 1u) form(x + 0.5f * CELL_W, y - up, r2, 1.0f, pc.me, kind(pc.mo[0]));
    }
    for (i = 0; i < NB; i++) if (f->b[i].on) {   /* (always a disc: what is seen is what eats) */
        const struct blast *b = &f->b[i];
        fb_var = (uint8_t)i;
        ball(b->x, b->y, blast_r(b), blast_s(b), b->age < 90.0f ? P_NEW : b->kind == 2u ? pc.s[b->by % NP].col : pc.me);
    }
    for (i = 0; i < NS; i++) if (f->s[i].on == 1u) mat(pc.mo[0], key_x(f->s[i].key), f->s[i].y, 5.6f, 1.0f, K.phase == PH_FIGHT && f->s[i].y <= GO_Y && f->s[i].y > GO_Y - 16.0f ? P_NEW : pc.me);      /* (white for a moment: from here on it goes over) */
    for (i = 0; i < NG; i++) if (f->g[i].on && f->g[i].wait <= 0) mat(pc.mo[0], f->g[i].x, f->g[i].y, 6.0f, 1.0f, pc.me);
    for (i = 0; i < NM; i++) if (f->m[i].on && f->m[i].y > -8.0f) { const uint32_t w = (f->m[i].foe + NP - 1u) % NP; mat(pc.mo[w], f->m[i].x, f->m[i].y, f->m[i].split ? 7.6f : 6.2f, 1.0f, pc.s[w].col); }
}
static void colours(void)
{
    const uint32_t me = K.me;
    uint32_t p, i, h[NP], k;
    for (p = 0; p < K.n; p++) h[p] = hue_i(F[K.linked ? side_of(p) : 0u].hue);
    if (K.n < 3u) h[1] = hue_apart(h[0], h[1]);
    else if (!K.linked) h[1] = (h[0] + HUES / 3u) % HUES, h[2] = (h[0] + HUES * 2u / 3u) % HUES;
    else h[1] = hue_apart(h[0], h[1]), h[2] = hue_third(h[0], h[1], h[2]);
    for (p = 0; p < K.n; p++) {
        const uint8_t *b = F[side_of(p)].body;
        k = 1u + h[p] + ((uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24);
        if (k == co.key[p]) continue;
        co.key[p] = k, co.hue[p] = (uint8_t)h[p], pal_player(p, h[p], b);
    }
    if (K.phase != PH_PICK) return;
    for (i = 0; i < HUES; i++) { float q[3]; hsl(5.0f * (float)(int32_t)i, hsl_s(F[0].body), hsl_l(F[0].body), q), co.sw[i] = RGB(c8(q[0]), c8(q[1]), c8(q[2])); }
    pc.hsl[0] = 'H', pc.hsl[1] = 0, num(pc.hsl, 5u * h[me]);
    for (i = 0; pc.hsl[i]; i++) { }
    pc.hsl[i] = ' ', pc.hsl[i + 1u] = 'S', pc.hsl[i + 2u] = 0, num(pc.hsl, (uint32_t)(int32_t)(100.0f * hsl_s(F[0].body) + 0.5f));
    for (; pc.hsl[i]; i++) { }
    pc.hsl[i] = ' ', pc.hsl[i + 1u] = 'L', pc.hsl[i + 2u] = 0, num(pc.hsl, (uint32_t)(int32_t)(100.0f * hsl_l(F[0].body) + 0.5f));
}
/* the envelope for the ground (look.c): the one that is set, and the note of now. Sustain runs until the shot is sure to go over; held for
 * longer (before a match) it waits at its end. Let go, the note goes on in the last part, wherever it was. The letters are put
 * under it (env_over, and before a match the knobs' names) */
static struct { uint8_t stage; } ep;
static uint32_t env_bars(uint32_t v) { return 1u + (v * (EV_P - 1u) + 50u) / 100u; }
static float nf(uint32_t v) { return (float)(int32_t)v; }
static void envelope(uint32_t now)
{
    const struct side *f = &F[0];
    const uint8_t *b = f->body;
    const uint32_t wa = env_bars(b[0]), wd = env_bars(b[1]), wr = env_bars(b[3]), P = EV_P;
    const float ta = env_a(b[0]), td = env_d(b[1]), tr = env_r(b[3]), sl = 0.01f * nf(b[2]), gate = (SHOT_Y - GO_Y) * 1000.0f / shot_v(f);
    const float t = nf(K.now - f->env_t0), held = f->env_g ? t : nf(f->env_t1 - f->env_t0), rel = f->env_g ? -1.0f : t - held, end = env_lv(b[0], b[1], b[2], held);
    const int live = f->env_t0 && (f->env_g || rel < tr + 260.0f);
    /* how far along, in bars: held, and let go */
    const float at = held < ta ? nf(P - wa) + nf(wa) * held / ta : held < ta + td ? nf(P) + nf(wd) * (held - ta) / td
        : nf(P + wd) + nf(2u * P - wd) * fm_minf((held - ta - td) / fm_maxf(gate - ta - td, 200.0f), 1.0f), ar = nf(3u * P) + nf(wr) * rel / tr;
    uint32_t i;
    ev_on = K.phase != PH_OVER, ev_y = K.phase == PH_PICK ? 136u : 108u;
    ep.stage = 4, pc.env = !live ? 0.0f : f->env_g ? end : env_rel(b[3], end, rel);
    for (i = 0; i < EV_N; i++) {
        const int in_r = i >= 3u * P;
        const float x = in_r ? tr * (nf(i - 3u * P) + 0.5f) / nf(wr) : 0.0f, w = (in_r ? ar : at) - nf(i);
        const float lv = i < P ? (i < P - wa ? 0.0f : env_lv(b[0], b[1], b[2], ta * nf(i + 1u - (P - wa)) / nf(wa))) : i < P + wd ? env_lv(b[0], b[1], b[2], ta + td * (nf(i - P) + 0.5f) / nf(wd)) : in_r ? env_rel(b[3], sl, x) : sl;
        uint32_t h;
        ev_a[i] = ev_h(lv), ev_n[i] = 0;
        if (!live || w <= 0.0f || i < P - wa || i >= 3u * P + wr) continue;
        h = in_r ? ev_h(env_rel(b[3], end, x)) : ev_a[i];
        ev_n[i] = (uint8_t)(w >= 1.0f ? h : 2u * (uint32_t)(int32_t)(0.5f * w * nf(h)));
    }
    if (live) ep.stage = !f->env_g ? 3u : t < ta ? 0u : t < ta + td ? 1u : 2u;
}
static int32_t part_x(uint32_t i) { return (int32_t)(EV_X + 4u * EV_P * i + 2u * EV_P) - 1; }         /* the middle of a part */
static void env_over(void)
{
    static const char *const L[4] = {"A", "D", "S", "R"};
    uint32_t i;
    if (ev_on) for (i = 0; i < 4u; i++) {
        if (i == ep.stage) px_box(part_x(i), (int32_t)(ev_y + EV_H) + 3, PX_W, 2, L[i], C_PAPER, pal_c(pc.me), 1); else px_text(part_x(i), (int32_t)(ev_y + EV_H) + 3, PX_W, 2, L[i], C_SOFT, 1);
    }
}
/* a form of mine is lost: the ground lights up at once and goes out in dots, back to where it was hit. Never twice within FLASH_GAP
 * (a volley must not flicker: under three a second) */
#define FLASH_GAP 420u
static struct { uint32_t t, hits; } fs;
static void flash(uint32_t now)
{
    uint32_t i, hits = 0;
    float u;
    for (i = 0; i < NC; i++) if (!(F[0].alive >> i & 1u)) hits |= 1u << i;
    if (K.phase != PH_FIGHT && K.phase != PH_KO) fs.hits = 0x3Fu, fs.t = 0;
    else {
        if ((hits & ~fs.hits) && (!fs.t || now - fs.t >= FLASH_GAP)) {
            for (i = 0; !((hits & ~fs.hits) >> i & 1u); i++) { }
            fs.t = now | 1u, fl.x = cell_x(i), fl.y = 212.0f;
        }
        fs.hits = hits;
    }
    u = fs.t ? ((float)(int32_t)(now - fs.t) - 70.0f) / 430.0f : 1.0f;
    fl.all = u >= 1.0f ? 0.0f : u <= 0.0f ? 256.0f : 300.0f * (1.0f - u) * (1.0f - u), fl.out = u <= 0.0f ? 0.0f : 1.3f * u;
}
#ifdef PLAT_WEB
static int32_t web_bat = 3;                      /* (a page has none: full, or what web_batt says) */
#define BATTERY() web_bat
#else
#define BATTERY() plat_battery()
#endif
static void begin_picture(void)
{
    uint32_t i, s, now = plat_ms(), was = pc_ms, all = 1, apart = 0, half;
    int j = plat_wifi_jank();
    const char *q;
    for (s = 1; s < K.n; s++) all &= F[s].ready, apart |= F[s].ready && !F[s].agree;
    q = set.cpu == 2u ? "2 MACHINES" : set.cpu ? "MACHINE" : K.linked ? (K.n > 2u && apart ? "MOVE CLOSER" : all ? "READY" : K.n > 2u ? "FOUND TWO" : "FOUND ONE") : j == -2 ? "NO RADIO" : j < 0 ? "STARTING" : K.full ? "GROUP FULL" : "NO ONE YET";
    pc_ms = now, pc.now = K.now, pc.t = (float)(int32_t)(now % 4096000u) * 0.001f, pc.phase = K.phase, pc.linked = K.linked, pc.say = now < ui.msg_until, pc.ph_t = K.now - K.ph_t;
    pc.bat = (int8_t)BATTERY(), pc.me = K.me, pc.n = K.n, pc.last = K.last_w, pc.split = K.n > 2u && F[1].alive && F[2].alive;
    for (s = 0; s < K.n; s++) {
        for (i = 0; i < 6u; i++) if (pc.s[s].alive & ~F[s].alive & 1u << i) pc.foe_hit[s][i] = now;
        i = k_count(F[s].alive);
        if (i < pc.s[s].n) pc.bar_t[s] = now | 1u;
        pc.s[s].n = (uint8_t)i, pc.s[s].alive = F[s].alive, mo_go(&pc.mo[s], F[s].mo, 0.45f), pc.s[s].chg = F[s].chg, pc.s[s].key = F[s].key, pc.s[s].col = (uint8_t)seat(s), pc.s[s].wins = K.hwins[seat(s)], pc.s[s].ready = F[s].ready;
        pc.s[s].aim = s && F[s].alive && k_to(s, F[s].key, &half) == 0u;
    }
    envelope(now);
    colours();
    ev_ink = lut[pc.me][0][12][0];
    flash(now);
    pc.f = F[0], pc.lvl += (bs_open[0] - pc.lvl) * 0.5f;
    pc.turn += (float)(int32_t)k_clamp((int32_t)(now - was), 0, 200) * 0.001f * (0.6f + 0.5f + 1.6f * pc.lvl);      /* its own clock: the sound drives it */
    if (pc.turn > 3200.0f) pc.turn = 0.0f;
    pc.left[0] = 0, num(pc.left, K.left);
    bg_on = K.phase != PH_PICK;                  /* what is left of the round, in the ground's large dots */
    for (i = 0; i < 7u; i++) for (bg_big[i] = 0, s = 0; s < 2u; s++) {
        const uint8_t *g = DM_09[s ? K.left % 10u : K.left / 10u % 10u];
        for (half = 0; half < 5u; half++) bg_big[i] |= (uint16_t)((g[half] >> i & 1u) << (half + 6u * s));
    }
    for (i = 0; q[i]; i++) pc.foe[i] = q[i];
    pc.foe[i] = 0, fb_n = 0;
    if (K.phase == PH_PICK) put_pick(); else put_sky();
}
/* over the picture, on black: a name, and beside it in a box what it is now. on: the box's colour, 0 white */
static void say(int32_t y, int32_t k, const char *a, const char *b, uint16_t on)
{
    const int32_t m = k * 2, wa = a[0] ? px_w(PX_W, k, a) + 2 * m : 0, wb = px_w(PX_W, k, b) + 2 * m, x = 120 - (wa + wb) / 2;
    if (y + 10 * k <= dw_y0 || y - k >= dw_y0 + STRIP) return;
    rect(x - k, y - k, wa + wb + 2 * k, 10 * k + k, C_BG);
    if (a[0]) px_text(x + m, y + m - k / 2, PX_W, k, a, C_INK, 0);
    rect(x + wa, y, wb, 9 * k, on ? on : C_INK), px_text(x + wa + m, y + m - k / 2, PX_W, k, b, C_PAPER, 0);
}
/* the health bars: mine stands on the left, the other's on the right, on every screen. Six parts, a form each, gone from the
 * top down (which of the forms is gone is seen on the ground, or for the others along the top edge). Rounds won stand by
 * them. Three: the right side is shared, the left one's above, the right one's below */
static void bar(uint32_t s)
{
    const int32_t x = s ? 230 : 4, two = s && pc.n > 2u, y = s == 2u ? 126 : 44, d = two ? 10 : 13;
    const uint16_t c = pal_c(pc.s[s].col);
    const uint32_t n = pc.s[s].n;
    const int hit = pc.bar_t[s] && pc_ms - pc.bar_t[s] < 700u && (pc_ms >> 6 & 1u);
    uint32_t i;
    for (i = 0; i < NC; i++) if (i >= NC - n || (hit && i == NC - n - 1u)) pill(x, y + (int32_t)i * d, 6, d - 3, i >= NC - n ? c : C_INK); else pill(x + 1, y + (int32_t)i * d + (d - 3) / 2 - 2, 4, 4, C_PALE);
    for (i = 0; i < pc.s[s].wins; i++) pill(x, s == 2u ? 192 + (int32_t)i * 9 : 32 - (int32_t)i * 9, 6, 6, C_INK);
}
static void sky_over(void)
{
    const struct side *f = &pc.f;
    uint32_t i;
    for (i = 0; i < NM; i++) if (f->m[i].on) { const uint32_t w = (f->m[i].foe + NP - 1u) % NP; trail(f->m[i].sx, f->m[i].sy, f->m[i].x, f->m[i].y, pc.mo[w], key_per((uint32_t)x_key(240.0f - f->m[i].sx)), 90.0f, pc.s[w].col, 0); }
    for (i = 0; i < NS; i++) if (f->s[i].on == 1u) trail(key_x(f->s[i].key), SHOT_Y, key_x(f->s[i].key), f->s[i].y, pc.mo[0], key_per(f->s[i].key), 196.0f, pc.me, f);
    for (i = 0; i < NG; i++) if (f->g[i].on && f->g[i].wait <= 0) trail(f->g[i].sx, f->g[i].sy, f->g[i].x, f->g[i].y, pc.mo[0], key_per((uint32_t)x_key(f->g[i].sx)), 110.0f, pc.me, 0);
    env_over();
    if (pc.phase == PH_FIGHT && pc_aim.on) { int32_t x = (int32_t)pc_aim.x, y = (int32_t)pc_aim.y; rect(x - 5, y, 4, 1, C_ACC), rect(x + 2, y, 4, 1, C_ACC), rect(x, y - 5, 1, 4, C_ACC), rect(x, y + 2, 1, 4, C_ACC); }
    for (i = 0; i < 6u; i++) {                   /* the others: only where they are, along the top edge, the other way round. Three: half an edge each */
        const uint32_t c = 5u - i, s = pc.split ? 1u + (i > 2u) : pc.n > 2u && !pc.s[1].alive ? 2u : 1u;
        const int hit = pc.foe_hit[s][c] && pc_ms - pc.foe_hit[s][c] < 700u && (pc_ms >> 6 & 1u);
        pill((int32_t)cell_x(i) - 12, 2, 24, 4, hit ? C_INK : pc.s[s].alive >> c & 1u ? pal_c(pc.s[s].col) : C_PALE);
    }
    for (i = 1; i < pc.n; i++) if (pc.s[i].aim) { int32_t x = 240 - (int32_t)key_x(pc.s[i].key); rect(x - 1, 9, 2, 3 + pc.s[i].chg * 9 / 255, pc.s[i].chg ? C_INK : C_SOFT); }      /* a last column that comes here; longer as one rises there */
    for (i = 0; i < NS; i++) pill(16 + (int32_t)i * 7, 233, 4, 4, f->s[i].on ? C_PALE : C_INK);      /* shots left */
    for (i = 0; i < STORE; i++) pill(168 + (int32_t)i * 7, 233, 4, 4, i < f->store ? C_ACC : C_PALE);
    for (i = 0; i < pc.n; i++) bar(i);
    if (pc.phase == PH_INTRO) {
        char t[6] = "";
        num(t, K.round ? K.round : 1u), say(104, 4, "ROUND", t, 0);
        if (!pc.linked) t[0] = (char)('1' + kj_lv), t[1] = 0, say(20, 2, "LV", t, 0);              /* how good the machine is by now */
    } else if (pc.phase == PH_KO) say(104, 4, "", pc.last >= EVEN ? "EVEN" : pc.last == pc.me ? "WON" : "LOST", pc.last < EVEN ? pal_c(pc.last) : 0);
    else if (pc.phase == PH_OVER) {
        uint32_t w = 0, tie = 0;
        for (i = 1; i < pc.n; i++) if (pc.s[i].wins > pc.s[w].wins) w = i, tie = 0; else tie |= pc.s[i].wins == pc.s[w].wins;
        say(104, 4, tie ? "" : "YOU", tie ? "DRAW" : w ? "LOSE" : "WIN", tie ? 0 : pal_c(pc.s[w].col));
    } else if (pc.n > 2u && !f->alive) say(104, 4, "", "OUT", 0);
    else if (f->chain > 1u && pc.now - f->chain_t < 800u) { char t[6] = ""; num(t, f->chain), say(16, 2, "CHAIN", t, 0); }
}
/* the battery, before a match: as many of three bars as it has; none left, an empty one in the loud colour. Powered by a
 * computer there is no level to read: USB. Not read yet: nothing */
static void battery(int32_t x, int32_t y)        /* its right end, its top */
{
    const uint16_t c = pc.bat ? C_SOFT : C_ACC;
    int32_t i;
    if (pc.bat < 0) return;
    if (pc.bat > 3) { px_text(x, y - 1, PX_W, 2, "USB", C_SOFT, 2); return; }
    x -= 23, rect(x + 1, y, 19, 1, c), rect(x + 1, y + 9, 19, 1, c), rect(x, y + 1, 1, 8, c), rect(x + 20, y + 1, 1, 8, c), rect(x + 21, y + 3, 2, 4, c);
    for (i = 0; i < pc.bat; i++) rect(x + 2 + i * 6, y + 2, 5, 6, C_INK);
}
/* the wave itself, one turn of it, in square dots; under it the ring laid out, a long mark for each of the four, and where it stands */
static void wave_scale(void)
{
    const struct morph mo = mo_at(pc.mo[0]);
    int32_t i, y, last = 0;
    for (i = 0; i < 20; i++) {
        y = (int32_t)(8.0f - 7.0f * wave_at(mo, ((float)i + 0.5f) / 20.0f, pc.f.al, 1.0f) + 0.5f);
        if (!i) last = y;
        rect(12 + 2 * i, 66 + 2 * (last < y ? last : y), 2, 2 * (last < y ? y - last : last - y) + 2, C_INK), last = y;
    }
    for (i = 0; i <= 8; i++) rect(12 + 5 * i, i & 1 ? 107 : 105, 1, i & 1 ? 4 : 6, C_SOFT);
    rect(11 + (int32_t)(pc.mo[0] * 10.0f + 0.5f), 102, 4, 11, C_INK);
}
/* what bends it: a square for each sine and one, lit, for the wave, each over what it goes into */
static void algo_over(void)
{
    static const char T[AL_N][2] = {"-", "1", "2", "3", "4", "5", "6"};
    const uint32_t al = pc.f.al, two = al == 4u || al == 6u, deep = al == 3u;
    const int32_t x = 12, y = deep ? 132 : 138;
    px_text(12, 118, PX_W, 2, "FM", C_SOFT, 0);
    px_text(40, 118, PX_W, 2, T[al], al ? C_INK : C_SOFT, 0);
    if (!al) return;
    if (two) rect(x, y, 6, 6, C_SOFT), rect(x + 12, y, 6, 6, C_SOFT), rect(x + 2, y + 6, 2, 4, C_SOFT), rect(x + 14, y + 6, 2, 4, C_SOFT), rect(x + 2, y + 9, 14, 2, C_SOFT);
    else rect(x + 6, y, 6, 6, C_SOFT), rect(x + 8, y + 6, 2, 5, C_SOFT);
    if (deep) rect(x + 6, y + 9, 6, 6, C_SOFT), rect(x + 8, y + 15, 2, 5, C_SOFT);
    rect(x + 6, y + (deep ? 18 : 11), 6, 6, C_INK);
}
static void pick_over(void)
{
    int32_t i;
    const int32_t me = 12 + 3 * co.hue[pc.me];
    px_text(12, 12, PX_W, 4, SPN[(pc.f.mo + MO_STEP / 2u) / MO_STEP & 3u], C_INK, 0);      /* the nearest */
    wave_scale(), algo_over();
    px_text(12, 48, PX_W, 2, OH_VER, C_SOFT, 0);
    i = 228 - px_w(PX_W, 2, pc.foe);
    if (pc.foe[0] == 'R') px_box(226, 12, PX_W, 2, pc.foe, C_PAPER, C_INK, 2), i -= 4;       /* READY */
    else px_text(228, 12, PX_W, 2, pc.foe, pc.linked || set.cpu ? C_INK : C_SOFT, 2);
    if (pc.foe[0] != 'M' || !pc.linked) {        /* whose colours: a square each (MOVE CLOSER needs the room) */
        rect(i - 14, 14, 8, 8, pc.linked ? pal_c(pc.s[1].col) : set.cpu ? C_INK : C_PALE);
        if (pc.n > 2u) rect(i - 24, 14, 8, 8, pal_c(pc.s[2].col));
    }
    px_text(228, 28, PX_W, 2, pc.hsl, C_SOFT, 2);
    battery(228, 49);
    if (pc.n > 2u) for (i = 1; i < 3; i++) rect(i > 1 ? 126 : 12, 3, 102, pc.s[i].ready ? 5 : 3, pal_c(pc.s[i].col));      /* which of the others lies where: left, right */
    for (i = 0; i < 4; i++) {                    /* a scale and where it stands */
        static const char *const NAME[4] = {"ATK", "DEC", "SUS", "REL"};
        const int32_t m = part_x((uint32_t)i), x = m - 21, k = x + 38 * pc.f.body[i] / 100;      /* (under its part of the envelope) */
        int32_t j;
        char v[8] = "";
        if (ui.knob_t && ui.knob == i && pc_ms - ui.knob_t < 1500u) {              /* turned just now: what it is, in ms, or for a level in % */
            const uint32_t b = pc.f.body[i];
            char *e = num(v, i == 2 ? b : (uint32_t)(int32_t)(i == 0 ? env_a(b) : i == 1 ? env_d(b) : env_r(b)));
            if (i == 2) e[0] = '%', e[1] = 0; else e[0] = 'M', e[1] = 'S', e[2] = 0;
        }
        if (v[0]) px_box(m, 190, PX_N, 2, v, C_PAPER, C_INK, 1); else if (i == ep.stage) px_box(m, 190, PX_W, 2, NAME[i], C_PAPER, pal_c(pc.me), 1); else px_text(m, 190, PX_W, 2, NAME[i], C_SOFT, 1);
        for (j = 0; j <= 40; j += 5) rect(x + j, 210, 1, 4, C_SOFT);
        rect(k, 207, 4, 10, C_INK);
    }
    for (i = 0; i < (int32_t)HUES; i++) rect(12 + 3 * i, i % 6 ? 226 : 224, 1, i % 6 ? 6 : 8, co.sw[i]);           /* the hues, a rule to tune along; mine, and small the others' */
    if (pc.linked) for (i = 1; i < pc.n; i++) rect(11 + 3 * co.hue[pc.s[i].col], 234, 3, 3, C_SOFT);
    rect(me - 1, 220, 3, 16, C_INK);
    if (pc.f.ready) say(150, 2, "", pc.linked || set.cpu ? "WAITING" : "READY", 0);
}
/* this firmware to another FM-1: how far it is in 27 columns, what goes on, and what the two buttons do */
static char *cat(char *d, const char *s) { while (*d) d++; while ((*d = *s) != 0) d++, s++; return d; }
static void give_name(char *t)                   /* what the other one runs, as people call it: 18 letters at most */
{
    const char *d = gv.id;
    uint32_t i;
    if (gv_loader()) { cat(t, "WAITING FOR MORE"); return; }
    for (i = 0; "FM-1_6837"[i] && d[i] == "FM-1_6837"[i]; i++) { }
    if (i == 9u && gv_len(d) >= 13u) { cat(t, "SYNWAV "), num(t, (uint32_t)(d[9] - '0') * 10u + (uint32_t)(d[10] - '0')), cat(t, "."), num(t, (uint32_t)(d[11] - '0') * 10u + (uint32_t)(d[12] - '0')); if (gv_len(d) >= 15u && (d[13] != '0' || d[14] != '0')) cat(t, "."), num(t, (uint32_t)(d[13] - '0') * 10u + (uint32_t)(d[14] - '0')); return; }
    if (gv_len(d) == 8u && d[5] == '0') cat(t, "M-VAVE ");
    for (i = 0; t[i]; i++) { }
    for (d += 5; *d && i < 18u; d++) t[i++] = *d;
    t[i] = 0;
}
static void give_over(void)
{
    static const char *const BIG[] = {"", "INSTALL", "GIVE", "GIVE", "GIVE", "GIVE", "GIVING", "GIVING", "GIVING", "GIVING", "DONE", "STOPPED",
        "GIVE", "GIVE", "GIVE", "GIVE", "GIVING", "TAKE", "TAKE", "TAKE", "TAKE", "TAKING", "CHECK", "INSTALL"};
    static const char *const WAY[GW_N] = {"GIVE BY CABLE", "GIVE BY AIR", "TAKE BY AIR"};
    static const char *const WHY[][2] = {{"", ""}, {"MY OWN COPY IS", "DAMAGED"}, {"NOTHING IS", "CONNECTED"}, {"IT DOES NOT", "ANSWER"}, {"THIS IS NOT", "AN FM-1"},
        {"INSTALL OFFICIAL", "FIRMWARE FIRST"}, {"IT TOOK NO MORE.", "NOTHING CHANGED"}, {"CUT OFF. PLUG IN", "AND GIVE AGAIN"}, {"IT DID NOT", "RESTART"}, {"WRITTEN. TURN IT", "OFF AND ON"}, {"IT RUNS", "ANOTHER ONE"}, {"ONLY ON", "A REAL FM-1"},
        {"NOT SIGNED. USE", "THE CABLE"}, {"THE OTHER ONE IS", "GONE. TRY AGAIN"}, {"COULD NOT WRITE.", "NOTHING CHANGED"}, {"NOT GENUINE.", "NOTHING CHANGED"}};
    const char *a = "", *b = "";
    char t[32] = "";
    int32_t i;
    const uint32_t s = pc_ms - gv.t;
    px_text(12, 12, PX_W, 4, BIG[gv.st], C_INK, 0);
    px_text(12, 48, PX_W, 2, "SYNWAV " OH_VER, C_SOFT, 0);
    battery(228, 49);
    switch (gv.st) {
    case GV_MENU: break;
    case GV_CHECK: a = "READING", b = "MY OWN COPY"; break;
    case GV_LOOK: a = gv.resume ? "PLUG IT IN AGAIN" : gv.same ? "THIS IS NOT" : s > 8000u ? "STILL NOTHING ON" : "PLUG THE OTHER", b = gv.resume ? "TO GO ON" : gv.same ? "AN FM-1" : s > 8000u ? "THE CABLE" : "FM-1 IN"; break;
    case GV_ASK: a = "WHO IS THERE"; break;
    case GV_OK: a = gv.same ? "THE SAME ALREADY" : gv_loader() ? "IT IS" : "IT RUNS", give_name(t), b = t; break;
    case GV_ONE: a = "1 OF 2", b = "KEEP IT PLUGGED"; break;
    case GV_TWO: a = "2 OF 2", b = "KEEP IT PLUGGED"; break;
    case GV_WAIT: case GV_BACK: a = "IT RESTARTS", b = "KEEP IT PLUGGED"; break;
    case GV_DONE: a = gv.way ? "IT HAS ALL OF IT" : "BOTH RUN", b = gv.way ? "AND INSTALLS IT" : "SYNWAV " OH_VER; break;
    case AG_READ: case AG_SIGN: a = "READING", b = "MY OWN COPY"; break;
    case AG_OFFER: a = "ON THE OTHER ONE", b = "CHOOSE TAKE BY AIR"; break;
    case AG_ASK: a = gv.same ? "IT HAS THE SAME" : "IT RUNS", give_name(t), b = t; break;
    case AG_SEND: a = "KEEP BOTH ON", b = "AND CLOSE"; break;
    case AT_LOOK: a = s > 12000u ? "BOTH MUST BE IN" : "ON THE OTHER ONE", b = s > 12000u ? "THE SAME GROUP" : "CHOOSE GIVE BY AIR"; break;
    case AT_OK: a = gv.same ? "THE SAME ALREADY" : "IT GIVES", give_name(t), b = t; break;
    case AT_ROOM: a = "ERASES DATA KEPT", b = "BY OLD FIRMWARE"; break;
    case AT_WAIT: a = "NOW PRESS PLAY ON", b = "THE OTHER ONE"; break;
    case AT_TAKE: a = "KEEP BOTH ON", b = "AND CLOSE"; break;
    case AT_CHECK: a = "IS IT GENUINE"; break;
    case AT_PUT: a = "DO NOT TURN IT OFF", b = "IT RESTARTS"; break;
    default: a = WHY[gv.err][0], b = WHY[gv.err][1];
    }
    if (gv.st == GV_MENU) {                      /* the three ways: SELECT turns to one */
        for (i = 0; i < (int32_t)GW_N; i++) if (i == (int32_t)gv.way) px_box(14, 88 + 32 * i, PX_W, 2, WAY[i], C_PAPER, C_INK, 0); else px_text(14, 88 + 32 * i, PX_W, 2, WAY[i], C_SOFT, 0);
        px_text(12, 184, PX_W, 2, "TURN SELECT", C_SOFT, 0);
    } else
    for (i = 0; i < 27; i++) {                   /* a column a key: lit as it fills */
        const int on = gv.st == GV_DONE || gv.st == AT_PUT || (gv.st >= GV_CHECK && gv.st != GV_FAIL && gv.st != AG_OFFER && gv.st != AG_ASK && i < (int32_t)gv.pct * 27 / 100), run = (gv.st == AG_OFFER || gv.st == AG_ASK || gv.st == AT_LOOK || gv.st == AT_WAIT || gv.st == GV_LOOK || gv.st == GV_ASK || gv.st == GV_WAIT || gv.st == GV_BACK) && (uint32_t)i == (pc_ms / 60u) % 27u;
        rect(12 + 8 * i, on || run ? 84 : 104, 5, on || run ? 40 : 20, on ? C_INK : run ? C_ACC : C_PALE);
    }
    px_text(12, 142, PX_W, 2, a, C_INK, 0), px_text(12, 160, PX_W, 2, b, C_INK, 0);
    if (gv.st == AG_ASK || gv.st == AT_WAIT) { t[0] = 0, num(cat(t, "NUMBER "), ar_code()), px_text(12, 184, PX_W, 2, t, C_ACC, 0); }          /* the same on both, or it is someone else's */
    if (gv.st == AG_SEND || (gv.st == GV_DONE && gv.way == GW_GIVE)) { t[0] = 0, num(cat(t, "SENT AGAIN "), wx.again), px_text(12, 184, PX_W, 2, t, C_SOFT, 0); }
    if (gv.st == AG_OFFER || gv.st == AT_LOOK) { t[0] = 0, num(cat(t, "GROUP "), (uint32_t)plat_wifi_group()), px_text(12, 184, PX_W, 2, t, C_SOFT, 0); }
    if (gv_can()) {
        i = 14 + px_w(PX_W, 2, "PLAY"), px_box(14, 214, PX_W, 2, "PLAY", C_PAPER, C_INK, 0);
        px_text(i + 8, 214, PX_W, 2, gv.st == GV_MENU ? "START" : gv.st == GV_OK || gv.st == AT_ROOM ? "REPLACE IT" : gv.st == GV_DONE ? "A GAME" : gv.st == AG_ASK ? "GIVE IT" : gv.st == AT_OK ? "TAKE IT" : "AGAIN", C_INK, 0);
    }
    if (!gv_busy()) px_box(226, 214, PX_W, 2, "HOME", C_PAPER, C_SOFT, 2);
}
static void paint(void)
{
    if (pc_y >= 240u) {
        if (plat_ms() - pc_ms < 33u) return;
        begin_picture(), pc_y = 0;
    }
    dw_y0 = (int32_t)pc_y;
    cv_begin(240u, STRIP, C_BG);
    if (gv.st) { give_over(), cv_blit(0, pc_y), pc_y += STRIP; return; }
    field_strip();
    if (pc.phase == PH_PICK) pick_over(); else sky_over();
    if (pc.say) say(150, 2, ui.msg[0], ui.msg[1], 0);
    cv_blit(0, pc_y);
    pc_y += STRIP;
}
void app_ui_init(void)
{
    plat_link_set_tempo(500000);
    plat_wifi_mode(WIFI_MODE_JANK);
    plat_link_enable(1);
    kj_mode = set.cpu;
    kj_init((uint32_t)(plat_dev_id() & 0xFFFF) << 16 | (plat_ticks24() >> 4 & 0xFFFFu) | 1u, net_send);
    my_body(), k_reset(0);
    (void)plat_net_udp_open(KJ_PORT, net_rx, 0);
    ar_send = give_tx, (void)plat_net_udp_open(AR_PORT, give_rx, 0);
    look_init(), lcd_fill(0, 0, 240, 240, C_BG);
    ui.up = 1;
}
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "phase")) *got = K.phase;
    else if (!strcmp(what, "alive0")) *got = F[0].alive;
    else if (!strcmp(what, "alive1")) *got = F[1].alive;
    else if (!strcmp(what, "store")) *got = F[0].store;
    else if (!strcmp(what, "wave")) *got = F[0].mo;
    else if (!strcmp(what, "tx")) *got = (int)K.n_tx;
    else return 0;
    return 1;
}
#endif
