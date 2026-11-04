/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Alexis Arakis (Bungle Society) */
/* Modular Compagnon on the FM-1: its controls (m1_ui_fm1.c) and the screen (m1_draw.c) on the host, a script of hands
 * on the FM-1's knobs and buttons. Checks each page's knobs, the sounds on PRESETS, the ARP, GLO's lines, the
 * companions, the night. Pictures of the moments that matter to OUTDIR/NAME.ppm. Exit 1 on a failure.
 *   cc -O1 -w -DMODULAR_ONE=1 -DFELUCCA_SLICE=0 -Ibuild/gen -Ifirmware/src -Itests -o build/host/m1_fm1 tests/m1_fm1.c -lm
 *   build/host/m1_fm1 OUTDIR */
#define main hostsim_main
#include "hostsim.c"
#undef main

/* ------------------------------------------------------------ LCD */
static uint16_t host_screen[240 * 240];
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++)
            host_screen[(y + j) * 240u + x + i] = (uint16_t)((c >> 8) | (c << 8));
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++)
            host_screen[(y + j) * 240u + x + i] = p[j * w + i];
}
#include "../firmware/src/gfx.c"

/* ------------------------------------------------------------ the FM-1's panel (panel.c), by hand */
#define FM1_NBTN 14u
enum { FM1_BTN_OCT_DOWN = 0, FM1_BTN_OCT_UP = 1 };   /* (fm1_input.h) */
enum { B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };
static struct { uint8_t btn[NB]; } panel = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}};   /* (label = matrix id) */
static uint32_t panel_btn_of(uint32_t id) { return id < NB ? id : NB; }
static uint32_t host_pressed, host_released, host_notes, host_leds;
static int32_t host_enc[NE];
static uint32_t fm1_input_edges(uint32_t *rel) { uint32_t p = host_pressed; *rel = host_released; host_pressed = host_released = 0; return p; }
static uint32_t fm1_input_note_edges(void) { uint32_t n = host_notes; host_notes = 0; return n; }
static int32_t panel_enc(uint32_t e) { int32_t s = host_enc[e]; host_enc[e] = 0; return s; }
static int32_t master_knob = 8000;
static void master_poll(void) {}
static void midi_take(void) {}
static void fm1_led_key(uint32_t k, int on) { host_leds = on ? host_leds | 1u << k : host_leds & ~(1u << k); }
static void apply_preset_to(track_t *t, uint32_t pi) { host_preset(t, ENGI_VILLE, pi); }
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
/* MENU's rows GLO uses (menu_items.c, ui.c), as plain values */
enum { MI_TUNE, MI_TCH1, MI_LOWCUT };
static uint32_t host_menu[3] = {50, 0, 0}, host_scr, host_saves, host_lcd_on = 1;
static uint32_t menu_n(uint32_t r) { return r == MI_TUNE ? 101u : r == MI_LOWCUT ? 3u : 18u; }
static uint32_t menu_get(uint32_t r) { return host_menu[r % 3u]; }
static void menu_put(uint32_t r, uint32_t v) { host_menu[r % 3u] = v; }
static const char *menu_vname(uint32_t r, uint32_t v)
{
    static char b[8];
    static const char *const EQ[3] = {"OFF", "LOW CUT", "BASS+"};
    if (r == MI_LOWCUT) return EQ[v % 3u];
    if (r == MI_TCH1 && v >= 16u) return v == 16u ? "OMNI" : "OFF";
    b[0] = '+';
    fmt_int(b + (r == MI_TUNE && (int32_t)v > 50), r == MI_TUNE ? (int32_t)v - 50 : (int32_t)v + 1);
    return b;
}
static const uint8_t SCR_MIN[5] = {0, 5, 15, 30, 60};
static uint32_t scr_get(void) { return host_scr; }
static void scr_put(uint32_t v) { host_scr = v; }
static void settings_save(void) { host_saves++; }
static void lcd_power(uint32_t s) { host_lcd_on = s != 0u; }
#ifndef HOST_HAS_FAVORITES
static struct { uint8_t factory[16][32]; uint32_t user, filter; } favorites;
#endif
static int param_kept(uint32_t i)
{
    return i == P_LEVEL || i == P_PAN || i == P_MUTE || (i >= P_AMODE && i <= P_SGATE) ||
           (i >= P_SLCR && i <= P_SLDEPTH) || i == P_CHRD || i == P_VOIC || i == P_SQNT;
}
static void track_defaults_steps(track_t *t) { (void)t; }
static void fm1_led_dim_level(uint32_t lo) { (void)lo; }
#include "../firmware/src/m1_ui_fm1.c"
#include "../firmware/src/m1_draw.c"

/* ------------------------------------------------------------ the script */
static const char *dir;
static uint32_t fails;
#define FAIL(...) (printf("m1_fm1: FAIL " __VA_ARGS__), printf("\n"), fails++)
static void shot(const char *name)
{
    char p[512];
    FILE *f;
    uint32_t i;
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    if (!(f = fopen(p, "wb")))
        return;
    fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t v = (uint16_t)((host_screen[i] >> 8) | (host_screen[i] << 8));
        uint8_t rgb[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 63u) << 2), (uint8_t)((v & 31u) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
static void run(uint32_t ms)
{
    uint32_t end = fm1_ms + ms;
    while ((int32_t)(fm1_ms - end) < 0) {
        m1_input();
        m1_leds();
        m1_draw();
        {
            uint32_t b;
            for (b = 0; b < 15u * 44100u / 1000u / CTL; b++)
                events_block(CTL);
        }
        if (cat.box[2] && (cat.box[0] + cat.box[2] > CAT_G || cat.box[1] + cat.box[3] > CAT_SCENE))
            FAIL("frame box off the grid (clip %u)", cat.clip);
        fm1_ms += 15u;
    }
}
static void press(uint32_t b) { host_pressed = 1u << b; run(60); host_released = 1u << b; run(60); }
static void turn(uint32_t e, int32_t s) { host_enc[e] = s; run(60); }

int main(int argc, char **argv)
{
    uint32_t k;
    dir = argc > 1 ? argv[1] : "build/m1_fm1";
    host_tracks_init();
    fm1_ms = 1000;
    m1_init();
    run(6500);
    shot("01_home");
    if (spl.on) FAIL("the opening never ends");

    turn(EN_PRESET, 1); run(300);                                           /* JUNO */
    shot("02_sound");
    if (m1.pad != 1 || M1T->p[P_E0] != VM_JUNO) FAIL("PRESETS: sound %u mode %d", m1.pad, M1T->p[P_E0]);
    for (k = 0; k < 20u; k++) turn(EN_PRESET, 1);                           /* (stops at the last) */
    if (m1.pad != 15) FAIL("PRESETS past the end: %u", m1.pad);
    for (k = 0; k < 15u; k++) turn(EN_PRESET, -1);                          /* back to MODULAR */
    run(2600);

    {   /* HOME: CUTOFF RESO DAY/NIGHT WINTER */
        int16_t c = M1T->p[P_E3], r = M1T->p[P_E4];
        turn(EN_K1, -3); turn(EN_K2, 2);
        if (M1T->p[P_E3] != c - 6 || M1T->p[P_E4] != r + 4) FAIL("HOME K1 K2: %d %d", M1T->p[P_E3], M1T->p[P_E4]);
        shot("03_knob");
    }
    press(B_ENV); run(200);
    shot("04_page_env");
    if (m1.page != PG_ENV || !(host_leds & 1u << B_ENV) || (host_leds & 1u << B_HOME)) FAIL("ENV page / LEDs");
    {
        int16_t a = M1T->p[P_ATK];
        turn(EN_K1, 1);
        if (M1T->p[P_ATK] != a + 1) FAIL("ENV K1: ATTACK %d", M1T->p[P_ATK]);
    }
    press(B_EDIT); run(200);
    shot("05_page_edit");
    {
        int16_t w = M1T->p[P_E1];
        turn(EN_K2, 1); run(200);
        shot("06_wave");
        if (M1T->p[P_E1] <= w) FAIL("EDIT K2: WAVE 1 %d -> %d", w, M1T->p[P_E1]);
        turn(EN_K4, 2);
        if (!M1T->p[P_LD_FLT]) FAIL("EDIT K4: FILTER MOD");
    }
    press(B_FX); run(200);
    turn(EN_K3, 1); run(200);
    shot("07_vintage");
    if (!m1_vintage) FAIL("FX K3: VINTAGE");
    turn(EN_K3, -1);
    if (m1_vintage) FAIL("FX K3: VINTAGE off");
    {
        uint32_t t0 = m1_dly_target;
        turn(EN_K1, 3);
        if (m1_dly_target <= t0) FAIL("FX K1: ECHO TIME");
    }
    run(2600);

    /* ARP: a tap on / off; held: K1 mode, K2 speed, K3 tempo */
    press(B_ARP);
    if (M1T->p[P_AMODE] != 1) FAIL("ARP tap: %d", M1T->p[P_AMODE]);
    {
        int16_t bpm = song.g[G_BPM];
        host_pressed = 1u << B_ARP; run(100);
        turn(EN_K1, 1); turn(EN_K2, -1); turn(EN_K3, 1); run(200);
        shot("08_arp");
        host_released = 1u << B_ARP; run(100);
        if (M1T->p[P_AMODE] != 2 || M1T->p[P_ARATE] != 4 || song.g[G_BPM] != bpm + 1)
            FAIL("ARP held: mode %d rate %d bpm %d", M1T->p[P_AMODE], M1T->p[P_ARATE], song.g[G_BPM]);
        if (m1.page != PG_FX || M1T->p[P_DLY] != m1.fader[3]) FAIL("ARP held turned the page's knobs");
    }
    press(B_ARP);
    if (M1T->p[P_AMODE]) FAIL("ARP tap off");

    /* GLO: K1 the line, K2 its value; the companion */
    press(B_GLO); run(400);
    shot("09_glo");
    if (!m1.globe) FAIL("GLO: not open");
    turn(EN_K2, 1); run(400);                                               /* COMPANION: FOX */
    if (PET != &PETS[1] || M1G[M1G_PET] != 1) FAIL("GLO COMPANION: %s", PET->name);
    turn(EN_K1, 1); turn(EN_K2, 1);                                         /* MOOD: CALM */
    turn(EN_SELECT, 1); turn(EN_PRESET, 2);                                 /* MIDI CHANNEL 1 -> 2 */
    turn(EN_K1, 1); turn(EN_K1, 1); turn(EN_K2, 1);                         /* SPEAKER EQ: LOW CUT */
    turn(EN_K1, 5); turn(EN_K2, 1); run(300);                               /* SLEEP: 5 MIN (the last line) */
    shot("10_glo_set");
    if (M1G[M1G_CAT] != 1 || host_menu[MI_TCH1] != 1 || host_menu[MI_LOWCUT] != 1 || host_scr != 1 || m1.grow != G1_SCR ||
        M1G[M1G_MAGIC] != 'M')
        FAIL("GLO: mood %u ch %u eq %u scr %u line %u", M1G[M1G_CAT], host_menu[MI_TCH1], host_menu[MI_LOWCUT], host_scr, m1.grow);
    if (m1.pad != 0) FAIL("GLO turned the sound");
    press(B_GLO); run(3000);
    shot("11_fox");
    if (m1.globe) FAIL("GLO: not closed");

    /* the night: HOME K3 down */
    press(B_HOME); run(2600);
    for (k = 0; k < 40u; k++) turn(EN_K3, -2);
    cat.next_life = fm1_ms;
    run(30000);
    shot("12_night");
    if (cat.clip != CAT_SLEEP) FAIL("not asleep at night (clip %u)", cat.clip);
    for (k = 0; k < 40u; k++) turn(EN_K3, 2);
    run(3000);
    if (cat.clip == CAT_SLEEP || cat.clip == CAT_ENDORT) FAIL("still asleep in the day");

    /* the fish: his aquarium */
    press(B_GLO); m1.grow = G1_PET; turn(EN_K2, 1); turn(EN_K2, 1); press(B_GLO); run(3000);
    shot("13_fish");
    if (!PET->water) FAIL("GLO: no fish (%s)", PET->name);
    /* the octave */
    press(B_OCTUP); run(200);
    if (song.octave != 1 || !(host_leds & 1u << B_OCTUP)) FAIL("OCT+");
    shot("14_octave");

    printf("m1_fm1: %s (%u failures)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
