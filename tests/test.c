/* Rules and AI tests: build.bat test */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/bot.h"
#include "../src/blackjack.h"

static int fails, checks;
#define OK(x) do { checks++; if (!(x)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static Card C(const char *s)
{
    static const char r[] = "23456789TJQKA", u[] = "cdhs";
    return MKCARD(strchr(r, s[0]) - r, strchr(u, s[1]) - u);
}
static uint32_t E(const char *s)
{
    Card c[7]; int n = 0;
    for (; *s; s += s[2] ? 3 : 2) c[n++] = C(s);
    return eval_cards(c, n);
}

static void test_eval(void)
{
    /* The known count of every 5-card hand type */
    static const int want[9] = {1302540, 1098240, 123552, 54912, 10200, 5108, 3744, 624, 40};
    int got[9] = {0};
    Card c[5];
    for (c[0] = 0; c[0] < 52; c[0]++) for (c[1] = c[0] + 1; c[1] < 52; c[1]++)
    for (c[2] = c[1] + 1; c[2] < 52; c[2]++) for (c[3] = c[2] + 1; c[3] < 52; c[3]++)
    for (c[4] = c[3] + 1; c[4] < 52; c[4]++) got[CATEGORY(eval_cards(c, 5))]++;
    for (int i = 0; i < 9; i++) OK(got[i] == want[i]);

    OK(E("As 2d 3c 4h 5s") < E("2d 3c 4h 5s 6s"));
    OK(CATEGORY(E("As 2d 3c 4h 5s Kd Kh")) == STRAIGHT);
    OK(E("Ah Ad 9c 9s 3d 3h Kc") == E("As Ac 9d 9h 2d 3s Ks"));
    OK(E("Kh Kd Ks 2c 2d 2h 5c") > E("Qh Qd Qs Ac Ad 7h 5c"));
    OK(CATEGORY(E("2h 9h Kh 4h 7h Ks Kd")) == FLUSH);
    OK(E("Ah Kd 9c 7s 5d 3h 2c") > E("Ah Qd 9c 7s 5d 3h 2c"));
    /* 7-card result equals the best of all 21 five-card hands */
    Rng r; rng_seed(&r, 7);
    for (int k = 0; k < 20000; k++) {
        Card d[52];
        for (int i = 0; i < 52; i++) d[i] = (Card)i;
        shuffle(&r, d, 52);
        uint32_t best = 0;
        for (int a = 0; a < 7; a++) for (int b = a + 1; b < 7; b++) {
            Card h[5]; int n = 0;
            for (int i = 0; i < 7; i++) if (i != a && i != b) h[n++] = d[i];
            uint32_t v = eval_cards(h, 5);
            if (v > best) best = v;
        }
        if (best != eval_cards(d, 7)) { OK(!"7-card evaluation"); break; }
        if (__builtin_popcount(best_five(d, 7)) != 5) { OK(!"best five"); break; }
    }
    OK(preflop_pct(C("As"), C("Ah")) == 0);
    OK(preflop_pct(C("7s"), C("2h")) > 0.9f);
    OK(preflop_pct(C("As"), C("Ks")) < 0.03f);
}

static void table(Holdem *h, int n, const int64_t *stacks)
{
    he_init(h, 1 * CHIP, 2 * CHIP, true);
    for (int i = 0; i < n; i++) { h->s[i].used = true; h->s[i].stack = stacks[i] * CHIP; }
}
/* Start with the button on seat 0 (or heads-up with seat 0 as small blind). */
static void start_at(Holdem *h, int n)
{
    h->bb_seat = n > 2 ? 1 : 1; h->sb_seat = 0; h->button = n > 2 ? n - 1 : 0;
    if (n == 2) h->bb_seat = 0;
    he_start(h);
}
#define DO(t, x) he_act(&h, (Action){t, (int64_t)(x) * CHIP})

static void test_holdem(void)
{
    Holdem h;
    /* Positions and order */
    table(&h, 4, (int64_t[]){200, 200, 200, 200});
    start_at(&h, 4);
    OK(h.button == 0 && h.sb_seat == 1 && h.bb_seat == 2 && h.to_act == 3);
    Legal l = he_legal(&h);
    OK(l.to_call == 2 * CHIP && l.min_to == 4 * CHIP && l.max_to == 200 * CHIP);
    DO(ACT_RAISE, 10);
    l = he_legal(&h);
    OK(h.to_act == 0 && l.min_to == 18 * CHIP);       /* min raise is the last raise, 8 */
    DO(ACT_RAISE, 12);                                /* too small, corrected */
    OK(h.cur_bet == 18 * CHIP);
    DO(ACT_FOLD, 0); DO(ACT_FOLD, 0); DO(ACT_CALL, 0);
    OK(h.nboard == 3 && h.to_act == 3 && he_pot(&h) == 39 * CHIP);
    DO(ACT_CHECK, 0); DO(ACT_BET, 20); DO(ACT_FOLD, 0);
    OK(!h.playing && h.s[0].stack == 221 * CHIP);     /* uncalled 20 returned, pot 39 won */

    /* The big blind has the option */
    table(&h, 3, (int64_t[]){100, 100, 100});
    start_at(&h, 3);
    DO(ACT_CALL, 0); DO(ACT_CALL, 0);
    OK(h.nboard == 0 && h.to_act == h.bb_seat && he_legal(&h).can_raise);
    DO(ACT_CHECK, 0);
    OK(h.nboard == 3 && h.to_act == h.sb_seat);

    /* Heads-up: the button is the small blind, first before the flop, last after */
    table(&h, 2, (int64_t[]){100, 100});
    start_at(&h, 2);
    OK(h.button == h.sb_seat && h.to_act == h.button);
    DO(ACT_CALL, 0); DO(ACT_CHECK, 0);
    OK(h.to_act == h.bb_seat);

    /* A short all-in does not reopen the betting */
    table(&h, 4, (int64_t[]){200, 200, 200, 13});
    start_at(&h, 4);                                  /* seat 3 acts first with 13 */
    h.to_act = 0;                                     /* let seat 0 open instead */
    DO(ACT_RAISE, 10);
    DO(ACT_CALL, 0); DO(ACT_CALL, 0);
    OK(h.to_act == 3);
    DO(ACT_RAISE, 13);
    OK(h.to_act == 0 && !he_legal(&h).can_raise && he_legal(&h).to_call == 3 * CHIP);

    /* Side pots: 20 / 50 / 100 / 100 */
    table(&h, 4, (int64_t[]){20, 50, 100, 100});
    start_at(&h, 4);
    DO(ACT_RAISE, 100); DO(ACT_CALL, 0); DO(ACT_CALL, 0); DO(ACT_CALL, 0);
    Pot p[SEATS];
    int n = he_pots(&h, p);
    OK(n == 3 && p[0].amt == 80 * CHIP && p[1].amt == 90 * CHIP && p[2].amt == 100 * CHIP);
    int64_t sum = 0;
    for (int i = 0; i < 4; i++) sum += h.s[i].stack;
    OK(!h.playing && sum == 270 * CHIP);

    /* Dead button: the small blind busts, so nobody posts from that seat */
    table(&h, 4, (int64_t[]){100, 100, 100, 100});
    start_at(&h, 4);
    DO(ACT_FOLD, 0); DO(ACT_FOLD, 0); DO(ACT_FOLD, 0);
    OK(!h.playing);
    h.s[2].stack = 0; h.s[2].used = false;            /* seat 2 was the big blind */
    he_start(&h);
    OK(h.bb_seat == 3 && h.sb_seat == 2 && h.button == 1 && he_pot(&h) == 2 * CHIP);
}

static const Style FISH = {0.50f, 0.25f, 0.15f, 0.80f, 0.10f};
static const Style REG = {0.27f, 0.65f, 0.30f, 0.25f, 0.65f};
static const Style SHARK = {0.25f, 0.80f, 0.42f, 0.15f, 1.00f};

/* Plays hands, checking that no chip is ever created or lost. */
static void play(const Style *a, const Style *b, const Style *rest, int hands, double *res_a, double *res_b)
{
    static Holdem h;
    Rng rng; rng_seed(&rng, 99);
    he_init(&h, CHIP, 2 * CHIP, false);
    rng_seed(&h.rng, 1234);
    double net[SEATS] = {0};
    int vp[SEATS] = {0};
    for (int k = 0; k < hands; k++) {
        int64_t before = 0, after = 0, rake = 0;
        for (int i = 0; i < SEATS; i++) {
            h.s[i].used = true;
            h.s[i].stack = (k % 7 == 0 ? 20 + rng_int(&rng, 200) : 200) * CHIP;
            before += h.s[i].stack; net[i] -= (double)h.s[i].stack;
        }
        h.ev_head = h.ev_tail = 0;
        if (!he_start(&h)) { OK(!"start"); return; }
        int steps = 0;
        while (h.playing && steps++ < 300) {
            int s = h.to_act;
            if (s < 0) { OK(!"nobody to act"); return; }
            BotView v; bot_view(&h, s, &v);
            const Style *st = s % 3 == 0 ? a : s % 3 == 1 ? b : rest;
            he_act(&h, bot_decide(&v, st, 0, &rng).act);
        }
        if (steps >= 300) { OK(!"hand never ends"); return; }
        HEvent e;
        while (he_event(&h, &e)) if (e.type == HE_RAKE) rake += e.amt;
        for (int i = 0; i < SEATS; i++) { after += h.s[i].stack; net[i] += (double)h.s[i].stack; vp[i] = h.s[i].n_vpip; }
        if (before != after + rake) { OK(!"chips conserved"); return; }
    }
    *res_a = (net[0] + net[3]) / 2 / (2 * CHIP) / hands * 100;
    *res_b = (net[1] + net[4]) / 2 / (2 * CHIP) / hands * 100;
    printf("  style A %+.1f bb/100 (plays %.0f%%), style B %+.1f (plays %.0f%%), rest %+.1f\n", *res_a,
        100.0 * vp[0] / hands, *res_b, 100.0 * vp[1] / hands, (net[2] + net[5]) / 2 / (2 * CHIP) / hands * 100);
}

/* Whole tournaments: seats empty out, blinds rise, one player ends with every chip. */
static void test_tournaments(void)
{
    static Holdem h;
    Rng rng; rng_seed(&rng, 5);
    static const Style *mix[3] = {&FISH, &REG, &SHARK};
    long total = 0;
    int wins[3] = {0}, most = 0;
    for (int g = 0; g < 250; g++) {
        he_init(&h, 10 * CHIP, 20 * CHIP, true);
        rng_seed(&h.rng, (uint64_t)g + 77);
        for (int i = 0; i < SEATS; i++) { h.s[i].used = true; h.s[i].stack = 1500 * CHIP; }
        int n = 0, last_bb = -1;
        for (;; n++) {
            int left = 0, last = 0;
            int64_t sum = 0;
            for (int i = 0; i < SEATS; i++) {
                sum += h.s[i].stack;
                h.s[i].used = h.s[i].stack > 0;
                if (h.s[i].used) { left++; last = i; }
            }
            if (sum != 9000 * CHIP) { OK(!"tournament chips conserved"); return; }
            if (left == 1) { wins[last % 3]++; break; }
            if (n > 1000) { OK(!"tournament never ends"); return; }
            if (n && n % 8 == 0 && h.bb < 4000 * CHIP) { h.sb = h.sb * 3 / 2 / CHIP * CHIP; h.bb = h.sb * 2; }
            h.ev_head = h.ev_tail = 0;
            if (!he_start(&h)) { OK(!"start"); return; }
            if (h.bb_seat == last_bb) { OK(!"nobody pays the big blind twice running"); return; }
            last_bb = h.bb_seat;
            if (left == 2 && h.button != h.sb_seat) { OK(!"heads-up button is the small blind"); return; }
            while (h.playing) {
                BotView v; bot_view(&h, h.to_act, &v);
                he_act(&h, bot_decide(&v, mix[h.to_act % 3], 0, &rng).act);
            }
        }
        total += n;
        if (n > most) most = n;
    }
    printf("250 tournaments, %.0f hands each (longest %d): fish won %d, regulars %d, sharks %d\n", (double)total / 250, most, wins[0], wins[1], wins[2]);
    OK(wins[2] > wins[0]);
}

static void test_bots(void)
{
    BotView v = {.hole = {C("As"), C("Ah")}, .nlive = 2};
    v.opp[1].live = true;
    Rng r; rng_seed(&r, 3);
    OK(fabsf(bot_equity(&v, 0, 60000, &r) - 0.852f) < 0.01f);          /* known: 85.2% */
    v.hole[0] = C("7d"); v.hole[1] = C("2c");
    OK(fabsf(bot_equity(&v, 0, 60000, &r) - 0.346f) < 0.01f);          /* known: 34.6% */
    double a = 0, b = 0;
    printf("Shark (A) v regular (B) v fish:\n");
    play(&SHARK, &REG, &FISH, 30000, &a, &b);
    OK(a > 0); OK(a > b);
}

static void test_blackjack(void)
{
    static Blackjack b;
    bool soft;
    OK(bj_total((Card[]){C("As"), C("Kd")}, 2, &soft) == 21 && soft);
    OK(bj_total((Card[]){C("As"), C("Kd"), C("5c")}, 3, &soft) == 16 && !soft);
    OK(bj_total((Card[]){C("As"), C("Ad"), C("9c")}, 3, &soft) == 21 && soft);
    bj_init(&b);
    rng_seed(&b.rng, 5);
    /* Perfect basic strategy should lose about 0.3% with these rules. */
    const int rounds = 6000000;
    double net = 0, bets = 0;
    int bjs = 0, dealt = 0, bad = 0;
    int64_t bank = 1000000000000;
    for (int i = 0; i < BJ_SEATS; i++) b.s[i].bank = bank;
    for (int k = 0; k < rounds; k++) {
        for (int i = 0; i < BJ_SEATS; i++) b.s[i].bet = 1000;
        bj_deal(&b);
        if (b.phase == BP_INSURANCE) for (int i = 0; i < BJ_SEATS; i++) bj_insure(&b, i, false);
        int steps = 0;
        while (b.phase == BP_PLAY && steps++ < 200) bj_move(&b, bj_basic(&b));
        BEvent e;
        while (bj_event(&b, &e)) if (e.type == BE_RESULT) { dealt++; bjs += e.a == BR_BLACKJACK; }
        if (b.phase != BP_BET || (b.nd > 2 && bj_total(b.d, b.nd, NULL) < 17)) bad++;
        bets += 1000.0 * BJ_SEATS;
    }
    for (int i = 0; i < BJ_SEATS; i++) net += (double)(b.s[i].bank - bank);
    printf("Blackjack: %.3f%% return over %d million hands, naturals 1 in %.1f\n",
        100 * net / bets, rounds * BJ_SEATS / 1000000, (double)dealt / bjs);
    OK(!bad);
    OK(net / bets > -0.0045 && net / bets < -0.0018);
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "all";      /* rules, bots, tournaments, blackjack or all */
    bool all = !strcmp(w, "all");
    if (all || !strcmp(w, "rules")) { test_eval(); test_holdem(); }
    if (all || !strcmp(w, "bots")) test_bots();
    if (all || !strcmp(w, "tournaments")) test_tournaments();
    if (all || !strcmp(w, "blackjack")) test_blackjack();
    printf("%s: %d checks, %d failed\n", w, checks, fails);
    return fails != 0;
}
