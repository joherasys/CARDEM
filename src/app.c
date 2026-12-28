#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ui.h"

Profile me;
static wchar_t save_path[600];
static enum { LOBBY, POKER, BJ } screen;
static enum { D_NONE, D_SETTINGS, D_STATS, D_LEAVE, D_CLOSE } dialog;
static bool want_close, want_full, bg_dirty = true;
static Bmp *bg;

#define START 100000                  /* $1,000 */

/* ---- profile ------------------------------------------------------------- */

static const struct { const char *key; bool wide; void *p; } fields[] = {
#define I(f) {#f, false, &me.f}
#define L(f) {#f, true, &me.f}
    L(bankroll), L(on_table), L(peak), L(big_pot), L(net_cash), L(net_tour), L(net_bj),
    I(stakes), I(hands), I(hands_won), I(tours), I(tour_wins), I(tour_cashes), I(bj_hands), I(bj_won), I(bj_naturals),
    I(vol_fx), I(vol_room), I(speed), I(coach), I(four_color), I(back),
    I(last_stake), I(last_buyin), I(last_tour), I(last_bj)};
#define NFIELDS (sizeof fields / sizeof *fields)

void app_save(void)
{
    if (!save_path[0]) return;
    if (me.bankroll > me.peak) me.peak = me.bankroll;
    wchar_t tmp[610];
    swprintf(tmp, 610, L"%ls.tmp", save_path);
    FILE *f = _wfopen(tmp, L"wb");
    if (!f) return;
    for (size_t i = 0; i < NFIELDS; i++)
        fprintf(f, "%s=%lld\n", fields[i].key, fields[i].wide ? (long long)*(int64_t *)fields[i].p : (long long)*(int *)fields[i].p);
    bool ok = !ferror(f);
    if (fclose(f) == 0 && ok) MoveFileExW(tmp, save_path, MOVEFILE_REPLACE_EXISTING);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void load(void)
{
    me = (Profile){.bankroll = START, .peak = START, .vol_fx = 80, .vol_room = 45, .speed = 1, .last_buyin = 1};
    FILE *f = save_path[0] ? _wfopen(save_path, L"rb") : NULL;
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        long long v = strtoll(eq + 1, NULL, 10);
        for (size_t i = 0; i < NFIELDS; i++) if (!strcmp(line, fields[i].key)) {
            if (fields[i].wide) *(int64_t *)fields[i].p = v; else *(int *)fields[i].p = (int)v;
        }
    }
    fclose(f);
    if (me.bankroll < 0) me.bankroll = 0;
    if (me.on_table > 0) me.bankroll += me.on_table;  /* the app stopped while you sat at a table */
    me.on_table = 0;
    me.vol_fx = clampi(me.vol_fx, 0, 100); me.vol_room = clampi(me.vol_room, 0, 100);
    me.speed = clampi(me.speed, 0, 2); me.back = clampi(me.back, 0, 1);
    me.last_stake = clampi(me.last_stake, 0, 3); me.last_buyin = clampi(me.last_buyin, 0, 2);
    me.last_tour = clampi(me.last_tour, 0, 2); me.last_bj = clampi(me.last_bj, 0, 1);
}

static void apply_settings(void)
{
    snd_levels((float)me.vol_fx / 100, (float)me.vol_room / 100);
    if (art_four_color != !!me.four_color || art_back != me.back) {
        art_four_color = !!me.four_color; art_back = me.back;
        art_reset();
        bg_dirty = true;
    }
}

void app_init(const wchar_t *path)
{
    if (path) { wcsncpy(save_path, path, 599); save_path[599] = 0; }
    rng_seed_system(&fun);
    load();
    apply_settings();
}

/* ---- input --------------------------------------------------------------- */

static Mat view = {1, 0, 0, 1, 0, 0};

void app_mouse(int x, int y, bool pressed, bool released)
{
    ui.mx = ((float)x - view.e) / view.a; ui.my = ((float)y - view.f) / view.d;
    if (pressed) { ui.down = true; ui.clicked = true; }
    if (released) ui.down = false;
    ui.changed = true;
}
void app_wheel(int n) { ui.wheel += n; ui.changed = true; }
void app_key(int vk) { ui.key = vk; ui.changed = true; }

bool app_busy(void)
{
    return ui.changed || (screen == POKER && poker_busy()) || (screen == BJ && bjt_busy());
}
static bool at_risk(void) { return (screen == POKER && poker_at_risk()) || (screen == BJ && bjt_at_risk()); }
static void leave_table(void)
{
    if (screen == POKER) poker_leave();
    if (screen == BJ) bjt_leave();
    app_save();
}
bool app_ask_close(void)
{
    if (at_risk()) { dialog = D_CLOSE; ui.changed = true; return false; }
    leave_table();
    return true;
}
int app_screen(void) { return dialog ? -1 : (int)screen; }
bool app_wants_close(void) { return want_close; }
bool app_wants_fullscreen(void) { bool b = want_full; want_full = false; return b; }

void go_lobby(void) { screen = LOBBY; bg_dirty = true; snd_muted = false; app_save(); }
void open_settings(void) { dialog = D_SETTINGS; }
void ask_leave(void)
{
    if (at_risk()) dialog = D_LEAVE;
    else { leave_table(); go_lobby(); }
}

/* ---- lobby --------------------------------------------------------------- */

static const int64_t blinds[4][2] = {{100, 200}, {200, 500}, {500, 1000}, {2500, 5000}};
static const int64_t entry[3] = {5000, 20000, 100000};
static const char *stake_note[4] = {"Loose and friendly", "A few regulars", "Tough regulars", "Sharks"};

static void choice(float x, float y, float w, const char *a, const char *b, bool on, bool can, int *slot, int v)
{
    bool over = can && hot(x, y, w, 50);
    fill_rrect(x, y, w, 50, 8, solid(on ? 0x50e8c063 : over ? 0x28ffffff : 0x18ffffff));
    p_rrect(x + 0.7f, y + 0.7f, w - 1.4f, 48.6f, 8); p_stroke(on ? 2 : 1, solid(on ? 0xffe8c063 : 0x40ffffff));
    float al = can ? 1 : 0.4f;
    if (b) {
        text(F_UIB, 18, x + w / 2, y + 22, CENTER, alpha(0xffffffff, al), a);
        text(F_UI, 14, x + w / 2, y + 41, CENTER, alpha(0xffd8cfb8, al), b);
    } else text(F_UIB, 17, x + w / 2, y + 31, CENTER, alpha(0xffffffff, al), a);
    if (over && ui.clicked) { *slot = v; ui.clicked = false; ui.changed = true; snd_play(S_CLICK, 0.6f, 800); }
}

static void card_panel(float x, const char *title, const char *note)     /* part of the background */
{
    draw_shadow(x + 220, 545, 440, 440, 14, 24, 0.6f);
    panel(x, 320, 440, 440, 0.93f);
    text(F_SERIFB, 29, x + 220, 366, CENTER, 0xfff3d489, title);
    text(F_UI, 16, x + 220, 393, CENTER, 0xffc9c2b0, note);
}

static void lobby_still(void)         /* everything that never changes, drawn once */
{
    static const Card fan[5] = {MKCARD(8, SPADES), MKCARD(9, HEARTS), MKCARD(10, SPADES), MKCARD(11, HEARTS), MKCARD(12, SPADES)};
    for (int i = 0; i < 5; i++) {
        float a = ((float)i - 2) * 0.17f;
        draw_card(fan[i], 1300 + sinf(a) * 330, 440 - cosf(a) * 300, 172, a, 1, 1);
    }
    p_text(F_SERIFB, 104, 803, 172, CENTER, "CARDEM"); p_fill(solid(0x90000000));
    p_text(F_SERIFB, 104, 800, 168, CENTER, "CARDEM"); p_fill(linear(0, 90, 0xfffff0c0, 0, 172, 0xffc08a30));
    text(F_SERIF, 24, 800, 212, CENTER, 0xffe5dcc4, "Texas Hold'em and Blackjack");
    draw_chips(243500, 270, 215, 58);
    card_panel(110, "Hold'em Cash Game", "No limit, six seats. Come and go as you like.");
    card_panel(580, "Sit & Go Tournament", "Six players, rising blinds. Top two are paid.");
    card_panel(1050, "Blackjack", "Six decks. Blackjack pays 3 to 2.");
}

static void lobby(void)
{
    panel(610, 240, 380, 54, 0.85f);
    textf(F_UIB, 25, 800, 276, CENTER, 0xffffffff, "Bankroll  %s", money(me.bankroll));

    /* cash game */
    for (int i = 0; i < 4; i++) {
        char a[40];
        snprintf(a, sizeof a, "%s / %s", money(blinds[i][0]), money(blinds[i][1]));
        choice(134 + (float)(i % 2) * 199, 416 + (float)(i / 2) * 60, 193, a, stake_note[i], me.last_stake == i, me.bankroll >= blinds[i][1] * 50, &me.last_stake, i);
    }
    text(F_UI, 16, 330, 565, CENTER, 0xffd8cfb8, "Buy in for");
    int64_t bb = blinds[me.last_stake][1];
    for (int i = 0; i < 3; i++) {
        int64_t v = bb * (50 << i);
        choice(134 + (float)i * 133, 580, 126, money(v), (const char *[]){"50 big blinds", "100 big blinds", "200 big blinds"}[i], me.last_buyin == i, me.bankroll >= v, &me.last_buyin, i);
    }
    int64_t buy = bb * (50 << me.last_buyin);
    if (button(134, 676, 392, 58, "Take a seat", B_GOLD, 0, me.bankroll >= buy)) {
        me.bankroll -= buy; me.on_table = buy;
        poker_cash(blinds[me.last_stake][0], bb, buy, me.last_stake);
        screen = POKER; bg_dirty = true; app_save();
        return;
    }

    /* tournament */
    for (int i = 0; i < 3; i++) {
        char a[40], b[60];
        snprintf(a, sizeof a, "%s + %s", money(entry[i]), money(entry[i] / 10));
        snprintf(b, sizeof b, "Win %s, second gets %s", money(entry[i] * 6 * 65 / 100), money(entry[i] * 6 * 35 / 100));
        choice(604, 416 + (float)i * 60, 392, a, b, me.last_tour == i, me.bankroll >= entry[i] * 11 / 10, &me.last_tour, i);
    }
    text(F_UI, 16, 800, 624, CENTER, 0xffd8cfb8, "1,500 chips each. Blinds start at 10 / 20");
    text(F_UI, 16, 800, 647, CENTER, 0xffd8cfb8, "and go up every 8 hands.");
    int64_t fee = entry[me.last_tour] * 11 / 10;
    if (button(604, 676, 392, 58, "Enter", B_GOLD, 0, me.bankroll >= fee)) {
        me.bankroll -= fee; me.net_tour -= fee; me.tours++;
        poker_tour(entry[me.last_tour], me.last_tour);
        screen = POKER; bg_dirty = true; app_save();
        return;
    }

    /* blackjack */
    choice(1074, 416, 392, "$10 to $500", "Main floor", me.last_bj == 0, me.bankroll >= 1000, &me.last_bj, 0);
    choice(1074, 476, 392, "$100 to $5,000", "High-limit room", me.last_bj == 1, me.bankroll >= 10000, &me.last_bj, 1);
    static const char *rule[4] = {"Dealer stands on all 17s", "Double any two cards, and after a split", "Late surrender, split up to four hands", "Cut card dealt from a real six-deck shoe"};
    for (int i = 0; i < 4; i++) text(F_UI, 16, 1270, 563 + (float)i * 25, CENTER, 0xffd8cfb8, rule[i]);
    if (button(1074, 676, 392, 58, "Take a seat", B_GOLD, 0, me.bankroll >= (me.last_bj ? 10000 : 1000))) {
        if (me.last_bj) bjt_open(10000, 500000); else bjt_open(1000, 50000);
        screen = BJ; bg_dirty = true;
        return;
    }

    if (me.bankroll < 10000) {
        textf(F_UI, 18, 800, 800, CENTER, 0xffffe2a0, "Running low? The house will bring you back up to %s.", money(START));
        if (button(690, 814, 220, 44, "Take the stake", B_GREEN, 0, true)) { me.bankroll = START; me.stakes++; app_save(); }
    } else text(F_UI, 15, 800, 838, CENTER, 0xb0d8cfb8, "Play money only. F11 for full screen.");
    if (button(110, 800, 150, 46, "Statistics", B_DARK, 'S', true)) dialog = D_STATS;
    if (button(1340, 800, 150, 46, "Settings", B_DARK, 0, true)) dialog = D_SETTINGS;
}

/* ---- dialogs ------------------------------------------------------------- */

static void frame(float w, float h, const char *title)
{
    dim_all(0xa0 / 255.0f);
    draw_shadow(800, 460, w, h, 16, 40, 0.8f);
    panel(800 - w / 2, 450 - h / 2, w, h, 1);
    text(F_SERIFB, 28, 800, 450 - h / 2 + 46, CENTER, 0xfff3d489, title);
}
static void toggle(float y, const char *label, int *v, int n, const char *const *names)
{
    text(F_UI, 18, 540, y + 6, LEFT, 0xffe9e2d2, label);
    float w = 330.0f / (float)n;
    for (int i = 0; i < n; i++)
        if (button(740 + (float)i * w, y - 19, w - 6, 38, names[i], *v == i ? B_GOLD : B_DARK, 0, true)) { *v = i; apply_settings(); }
}

static void settings(void)
{
    frame(600, 520, "Settings");
    float a = (float)me.vol_fx / 100, b = (float)me.vol_room / 100;
    static int id_a, id_b;
    text(F_UI, 18, 540, 306, LEFT, 0xffe9e2d2, "Sound effects");
    if (slider(&id_a, 750, 300, 300, &a)) { me.vol_fx = (int)(a * 100 + 0.5f); apply_settings(); }
    text(F_UI, 18, 540, 356, LEFT, 0xffe9e2d2, "Room sounds");
    if (slider(&id_b, 750, 350, 300, &b)) { me.vol_room = (int)(b * 100 + 0.5f); apply_settings(); }
    toggle(406, "Game speed", &me.speed, 3, (const char *[]){"Relaxed", "Natural", "Fast"});
    toggle(456, "Coach", &me.coach, 2, (const char *[]){"Off", "On"});
    toggle(506, "Suit colors", &me.four_color, 2, (const char *[]){"Two", "Four"});
    toggle(556, "Card backs", &me.back, 2, (const char *[]){"Red", "Blue"});
    if (button(530, 630, 260, 50, "Full screen (F11)", B_DARK, 0, true)) want_full = true;
    if (button(810, 630, 260, 50, "Done", B_GOLD, K_ESC, true)) { dialog = D_NONE; app_save(); }
}

static void stats(void)
{
    frame(720, 560, "Statistics");
    const struct { const char *k; char v[48]; } row[] = {
        {"Bankroll", ""}, {"Highest bankroll", ""}, {"Stakes taken from the house", ""}, {"Hold'em hands played", ""}, {"Hold'em hands won", ""},
        {"Biggest pot won", ""}, {"Cash game result", ""}, {"Tournaments won / in the money / played", ""}, {"Tournament result", ""},
        {"Blackjack hands won / played", ""}, {"Blackjacks", ""}, {"Blackjack result", ""}};
    char v[12][64];
    snprintf(v[0], 64, "%s", money(me.bankroll + me.on_table)); snprintf(v[1], 64, "%s", money(me.peak));
    snprintf(v[2], 64, "%d", me.stakes); snprintf(v[3], 64, "%d", me.hands);
    snprintf(v[4], 64, "%d (%d%%)", me.hands_won, me.hands ? me.hands_won * 100 / me.hands : 0);
    snprintf(v[5], 64, "%s", money(me.big_pot)); snprintf(v[6], 64, "%s", money(me.net_cash));
    snprintf(v[7], 64, "%d / %d / %d", me.tour_wins, me.tour_cashes, me.tours); snprintf(v[8], 64, "%s", money(me.net_tour));
    snprintf(v[9], 64, "%d / %d", me.bj_won, me.bj_hands); snprintf(v[10], 64, "%d", me.bj_naturals); snprintf(v[11], 64, "%s", money(me.net_bj));
    for (int i = 0; i < 12; i++) {
        float y = 256 + (float)i * 31;
        if (i & 1) fill_rrect(470, y - 21, 660, 31, 4, solid(0x12ffffff));
        text(F_UI, 17, 485, y, LEFT, 0xffd8cfb8, row[i].k);
        text(F_UIB, 17, 1115, y, RIGHT, v[i][0] == '-' ? 0xffff9a8a : 0xffffffff, v[i]);
    }
    if (button(700, 655, 200, 48, "Close", B_GOLD, K_ESC, true)) dialog = D_NONE;
}

static void confirm(void)
{
    bool close = dialog == D_CLOSE;
    frame(620, 240, close ? "Close CARDEM?" : "Leave the table?");
    text(F_UI, 18, 800, 430, CENTER, 0xffe9e2d2, "You are in the middle of a game.");
    text(F_UI, 18, 800, 456, CENTER, 0xffe9e2d2, "Your bets, or your tournament entry, will be lost.");
    if (button(520, 495, 270, 50, close ? "Close anyway" : "Leave anyway", B_RED, 0, true)) {
        dialog = D_NONE;
        leave_table();
        if (close) want_close = true; else go_lobby();
        return;
    }
    if (button(810, 495, 270, 50, "Keep playing", B_GOLD, K_ESC, true)) dialog = D_NONE;
}

/* ---- frame --------------------------------------------------------------- */

void app_frame(Bmp *to, double dt)
{
    static int w, h;
    if (dt > 0.1) dt = 0.1;
    ui.t += dt;
    ui.changed = false;
    if (w != to->w || h != to->h || !bg) {
        w = to->w; h = to->h;
        float s = (float)w / 1600 < (float)h / 900 ? (float)w / 1600 : (float)h / 900;
        view = (Mat){s, 0, 0, s, ((float)w - 1600 * s) / 2, ((float)h - 900 * s) / 2};
        bmp_free(bg);
        bg = bmp_new(w, h);
        bg_dirty = true;
        art_reset(); gfx_text_reset();
    }
    g_m = view;
    if (!dialog) {
        if (screen == POKER) poker_update(dt);
        if (screen == BJ) bjt_update(dt);
    }
    if (bg_dirty) {
        g_to = bg;
        if (screen == LOBBY) { bg_lobby(bg); lobby_still(); } else if (screen == POKER) poker_background(bg); else bjt_background(bg);
        bg_dirty = false;
    }
    g_to = to; g_m = view;
    memcpy(to->px, bg->px, (size_t)w * (size_t)h * 4);
    ui.blocked = dialog != D_NONE;
    int was = screen;
    if (screen == LOBBY) lobby(); else if (screen == POKER) poker_draw(); else bjt_draw();
    if (was != (int)screen) ui.changed = true;
    ui.blocked = false;
    switch (dialog) {
    case D_SETTINGS: settings(); break;
    case D_STATS: stats(); break;
    case D_LEAVE: case D_CLOSE: confirm(); break;
    default: break;
    }
    if (ui.clicked) ui.clicked = false;
    if (!ui.down) ui.drag = NULL;
    ui.key = 0; ui.wheel = 0;
}
