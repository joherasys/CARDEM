/* Plays the real app without a window. Saves screenshots, or clicks at random
   for a long time to look for crashes and money that appears from nowhere.
     play shots <folder>          play soak <frames> <seed> */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui.h"

static Bmp *b;
int check_fails;
static void save(const char *dir, const char *name)
{
    char path[400];
    snprintf(path, sizeof path, "%s/%s.bmp", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t h[13] = {0}; int size = b->w * b->h * 4;
    h[0] = (uint32_t)(54 + size); h[2] = 54; h[3] = 40; h[4] = (uint32_t)b->w; h[5] = (uint32_t)-b->h; h[6] = 1 | 32 << 16;
    fwrite("BM", 1, 2, f); fwrite(h, 4, 13, f); fwrite(b->px, 1, (size_t)size, f); fclose(f);
}
static void run(double secs) { for (double t = 0; t < secs; t += 0.033) app_frame(b, 0.033); }
static void click(float x, float y)
{
    float s = (float)b->w / 1600;
    app_mouse((int)(x * s), (int)(y * s), true, false); app_frame(b, 0.016);
    app_mouse((int)(x * s), (int)(y * s), false, true); app_frame(b, 0.016);
}

static void timing(const char *what)
{
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    for (int i = 0; i < 150; i++) app_frame(b, 0.0001);
    QueryPerformanceCounter(&t1);
    printf("%s %.2f ms per frame\n", what, (double)(t1.QuadPart - t0.QuadPart) * 1000 / (double)f.QuadPart / 150);
}

int main(int argc, char **argv)
{
    if (argc < 3) return 1;
    if (!strcmp(argv[1], "shots")) {
        const char *d = argv[2];
        b = bmp_new(1366, 768);
        app_init(NULL);
        run(0.1); save(d, "1_lobby"); timing("lobby");
        me.coach = 1; me.bankroll = 500000;
        click(330, 705); run(5); save(d, "2_deal");
        run(14); save(d, "3_turn"); timing("poker");
        for (int i = 0; i < 40; i++) { app_key('C'); run(1.0); if (i == 6) save(d, "4_play"); if (i == 12) save(d, "5_play"); if (i == 20) save(d, "6_play"); }
        poker_leave(); go_lobby(); run(0.1);
        click(1270, 705); run(2); save(d, "7_bj_bet");
        click(558, 828); click(480, 828); click(1017, 827); run(7); save(d, "8_bj"); timing("blackjack");
        for (int i = 0; i < 30; i++) { app_key(i % 3 ? 'S' : 'N'); run(0.7); if (i == 2) save(d, "9_bj"); if (i == 8) save(d, "a_bj"); if (i == 13) save(d, "b_bj"); }
        bjt_leave(); go_lobby(); run(0.1); click(800, 705); run(4);
        for (int i = 0; i < 60; i++) { char n[8]; if (i % 7 == 6) { click(1510, 759); app_key('R'); } else app_key(i % 3 ? 'C' : ' '); run(1.2); snprintf(n, sizeof n, "t%02d", i); if (i % 6 == 5) save(d, n); }
        open_settings(); run(0.1); save(d, "c_settings"); timing("dialog");
        return 0;
    }
    uint64_t visits = argc > 3 ? (uint64_t)atoll(argv[3]) : 1;
    long frames = atol(argv[2]);
    Rng r; rng_seed(&r, argc > 3 ? (uint64_t)atoll(argv[3]) : 1);
    b = bmp_new(240, 135);
    app_init(NULL);
    static const int keys[] = {'F','C','C','C','R','R','H','S','S','D','P','U','Y','N',' ',' ','1','2','3','9','X',K_ENTER,K_ESC,K_UP,K_DOWN};
    for (long i = 0; i < frames; i++) {
        if (app_screen() == 0) {      /* sit down somewhere */
            if (me.bankroll < 300000) me.bankroll = 300000;
            click((float[]){330, 800, 1270}[visits++ % 3], 705);
        }
        if (app_screen() < 0) app_key(K_ESC);
        if (app_screen() == 2 && me.bankroll < 1000) me.bankroll = 300000;
        int k = rng_int(&r, 10);
        if (k < 7) app_key(keys[rng_int(&r, (int)(sizeof keys / sizeof *keys))]);
        else if (k < 8 && (app_screen() <= 0 || rng_int(&r, 12) == 0)) click((float)rng_int(&r, 1600), (float)rng_int(&r, 900));
        else if (k < 9) click(900 + (float)rng_int(&r, 700), 740 + (float)rng_int(&r, 140));
        else app_wheel(rng_int(&r, 2) ? 1 : -1);
        for (int j = 0; j < 12; j++) { if (app_screen() == 1) poker_update(0.1); if (app_screen() == 2) bjt_update(0.1); }
        app_frame(b, 0.1);
        if (rng_int(&r, 3000) == 0) { bmp_free(b); int w = 150 + rng_int(&r, 200); b = bmp_new(w, 90 + rng_int(&r, 120)); }
        if (rng_int(&r, 4000) == 0) me.bankroll += 1000000;
        if (me.bankroll < 0 || me.on_table < 0) { printf("FAIL: negative money at frame %ld\n", i); return 1; }
        if (check_fails) { printf("FAIL: shown chips differ from real chips at frame %ld (screen %d)\n", i, app_screen()); return 1; }
    }
    printf("soak seed %s ok: %d hold'em hands, %d tournaments, %d blackjack hands, bankroll %s\n", argc > 3 ? argv[3] : "1",
        me.hands, me.tours, me.bj_hands, money(me.bankroll));
    return 0;
}
