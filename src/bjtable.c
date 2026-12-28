/* The blackjack table: five spots, you in the middle. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ui.h"
#include "blackjack.h"

#define HUMAN 2
#define SHOE_X 1290.0f
#define SHOE_Y 108.0f
#define BIN_X 330.0f
#define BIN_Y 112.0f
#define TRAY_X 800.0f
#define TRAY_Y 72.0f
static const struct { float x, y, hx, hy, fx, fy; } at[BJ_SEATS] = {   /* bet, hand, face; seat 0 is on the right */
    {1290, 306, 1178, 262, 1396, 352}, {1096, 506, 1034, 420, 1168, 600}, {800, 604, 800, 477, 800, 690},
    {504, 506, 566, 420, 432, 600}, {310, 306, 422, 262, 204, 352}};

typedef struct { VCard c[22]; int n; int64_t bet; char res[40]; Color res_c; bool done; } VHand;
typedef struct {
    int who; int64_t bank;
    VHand h[BJ_HANDS]; int nh;
    int64_t ins; int64_t base;
    char say[80], label[32]; double say_until, label_until, mood_until, blink; int mood;
    int streak;
} Seat;
static Blackjack B;
static Seat seat[BJ_SEATS];
static VCard dealer[22]; static int nd;
static Fly fly[NFLY];
static double now, wait_until, act_at;
static bool betting, settled, decided, skipping, asked, dealt_any, ins_pending;
static int64_t lo, hi, my_bet, last_bet, start_bank;
static char message[120]; static double msg_until;
static float bin_full;
static BjMove plan;
static char limits[32];

static void say_msg(const char *s, double secs) { snprintf(message, sizeof message, "%s", s); msg_until = now + secs; }
static void speak(int s, int what, float p)
{
    if (seat[s].who < 0 || rng_f(&fun) > p) return;
    snprintf(seat[s].say, sizeof seat[s].say, "%s", cast_line(seat[s].who, what, &fun));
    seat[s].say_until = now + 3.2;
}

static void ai_sit(int i)
{
    for (;;) {
        int c = rng_int(&fun, NCAST);
        bool used = false;
        for (int j = 0; j < BJ_SEATS; j++) if (seat[j].who == c) used = true;
        if (used) continue;
        memset(&seat[i], 0, sizeof seat[i]);
        seat[i].who = c;
        break;
    }
    seat[i].base = lo * (1 + rng_int(&fun, 5));
    B.s[i].bank = seat[i].bank = lo * (40 + rng_int(&fun, 120));
}

static void place_bets(void)
{
    betting = true; decided = skipping = asked = ins_pending = false;
    snd_muted = false;
    nd = 0;
    for (int i = 0; i < BJ_SEATS; i++) {
        Seat *s = &seat[i];
        s->nh = 0; s->ins = 0; s->label_until = 0;
        for (int j = 0; j < BJ_HANDS; j++) s->h[j] = (VHand){0};
        if (i == HUMAN) { B.s[i].bank = s->bank = me.bankroll; continue; }
        if (s->who < 0) { if (rng_f(&fun) < 0.12f) { ai_sit(i); speak(i, SAY_HELLO, 0.9f); } else continue; }
        if (B.s[i].bank < lo * 2 || (rng_f(&fun) < 0.012f)) {
            speak(i, SAY_BUST, 0);
            s->who = -2; B.s[i].bet = 0; B.s[i].bank = 0;
            continue;
        }
        /* Some press after a win, some chase after a loss, some never change. */
        int kind = s->who % 3;
        int64_t bet = s->base;
        if (kind == 1 && s->streak > 0) bet = s->base * (1 + (s->streak > 3 ? 3 : s->streak));
        if (kind == 2 && s->streak < 0) bet = s->base << (-s->streak > 3 ? 3 : -s->streak);
        if (bet > hi) bet = hi;
        if (bet > B.s[i].bank) bet = B.s[i].bank - B.s[i].bank % 500;
        if (bet < lo) bet = lo;
        B.s[i].bet = bet; s->nh = 1;
        s->bank -= bet;
        fly_add(fly, bet, at[i].fx, at[i].fy, at[i].x, at[i].y, now + 0.2 + rng_f(&fun) * 1.2, 0.3f, &s->h[0].bet);
    }
    my_bet = last_bet;
    if (my_bet > hi) my_bet = hi;
    if (my_bet > me.bankroll) my_bet = 0;
}

void bjt_open(int64_t min, int64_t max)
{
    bj_init(&B);
    lo = min; hi = max;
    snprintf(limits, sizeof limits, "%s-%s", money(min), money(max));
    now = 0; wait_until = 0.3; bin_full = 0; dealt_any = false; last_bet = 0; msg_until = 0;
    memset(fly, 0, sizeof fly);
    for (int i = 0; i < BJ_SEATS; i++) { memset(&seat[i], 0, sizeof seat[i]); seat[i].who = i == HUMAN ? -1 : -2; }
    int n = 2 + rng_int(&fun, 3);
    while (n > 0) { int i = rng_int(&fun, BJ_SEATS); if (seat[i].who == -2) { ai_sit(i); speak(i, SAY_HELLO, 0.4f); n--; } }
    place_bets();
}
bool bjt_at_risk(void) { return !betting && !settled; }
void bjt_leave(void)
{
    if (!betting && !settled) { me.bankroll = B.s[HUMAN].bank; me.net_bj += me.bankroll - start_bank; }
    betting = true;
    snd_muted = false;
}
void bjt_background(Bmp *b) { bg_blackjack(b, limits); }

static bool my_turn(void) { return !betting && B.phase == BP_PLAY && B.seat == HUMAN && B.ev_head == B.ev_tail && now >= wait_until; }
static bool my_insurance(void) { return !betting && B.phase == BP_INSURANCE && ins_pending && !B.s[HUMAN].asked && now >= wait_until; }
bool bjt_busy(void)
{
    if (betting) { for (int i = 0; i < NFLY; i++) if (fly[i].on) return true; return now < 2 || now < msg_until; }
    return !my_turn() && !my_insurance();
}

/* ---- layout -------------------------------------------------------------- */

static float card_h(int s) { return s == HUMAN ? (seat[s].nh > 2 ? 110.0f : 132.0f) : seat[s].nh > 1 ? 84.0f : 102.0f; }
static void hand_xy(int s, int j, float *x, float *y)
{
    float gap = s == HUMAN ? (seat[s].nh > 2 ? 138.0f : 180.0f) : 74.0f;
    *x = at[s].hx + (((float)(seat[s].nh - 1)) / 2 - (float)j) * gap;          /* first hand on the dealer's left */
    *y = at[s].hy;
}
static void card_xy(int s, int j, int k, float *x, float *y)
{
    hand_xy(s, j, x, y);
    float d = card_h(s) * 0.2f;
    *x += ((float)k - 0.5f) * d; *y -= ((float)k - 0.5f) * d * 0.62f;
}
static void bet_xy(int s, int j, float *x, float *y)
{
    *x = at[s].x; *y = at[s].y;
    if (seat[s].nh > 1) { float hx, hy; hand_xy(s, j, &hx, &hy); *x = at[s].x + (hx - at[s].hx) * (s == HUMAN ? 1 : 0.6f); }
}
static void relayout(int s)
{
    for (int j = 0; j < seat[s].nh; j++) for (int k = 0; k < seat[s].h[j].n; k++) {
        float x, y;
        card_xy(s, j, k, &x, &y);
        seat[s].h[j].c[k].h = card_h(s);
        vc_to(&seat[s].h[j].c[k], now, x, y, 0, 0, 0.3f);
    }
}
static float dealer_x(int k) { return k < 2 ? 754 + (float)k * 92 : 846 + (float)(k - 1) * 50; }

/* ---- playing back what happened ------------------------------------------ */

static double play(const BEvent *e)
{
    Seat *s = e->seat >= 0 ? &seat[e->seat] : NULL;
    VHand *h = s ? &s->h[e->hand] : NULL;
    float x, y;
    char t[64];
    switch (e->type) {
    case BE_SHUFFLE:
        say_msg(dealt_any ? "The cut card came out. Shuffling six decks." : "Shuffling six decks.", 2.6);
        bin_full = 0;
        snd_play(S_SHUFFLE, 0.9f, SHOE_X);
        return 2.4;
    case BE_BURN: snd_play(S_DEAL, 0.5f, SHOE_X); bin_full = 0.02f; return 0.35;
    case BE_CARD:
        dealt_any = true;
        if (!s) {
            VCard *v = &dealer[nd];
            vc_put(v, e->card, false, SHOE_X - 70, SHOE_Y, -2.6f, 120);
            vc_to(v, now, dealer_x(nd), 176, 0, 0, 0.34f);
            if (e->a != 1) v->flip = now + 0.3;
            nd++;
            snd_play(S_DEAL, 0.75f, 800);
            return nd <= 2 ? 0.34 : 0.75;
        }
        vc_put(&h->c[h->n], e->card, false, SHOE_X - 70, SHOE_Y, -2.6f, card_h(e->seat));
        card_xy(e->seat, e->hand, h->n, &x, &y);
        vc_to(&h->c[h->n], now, x, y, 0, 0, 0.32f);
        h->c[h->n].flip = now + 0.24;
        h->n++;
        snd_play(S_DEAL, 0.75f, x);
        return B.phase == BP_BET || h->n > 2 ? 0.55 : 0.33;
    case BE_INSURE:
        say_msg("Insurance?", 3);
        for (int i = 0; i < BJ_SEATS; i++) if (i != HUMAN && B.s[i].nh) {
            bool yes = cast[seat[i].who].tier == 0 && rng_f(&fun) < 0.3f;
            bj_insure(&B, i, yes);
            if (yes) {
                seat[i].bank -= B.s[i].insurance ? B.s[i].insurance : 0;
                fly_add(fly, B.s[i].insurance, at[i].fx, at[i].fy, at[i].x + (800 - at[i].x) * 0.10f, at[i].y - 40, now, 0.3f, &seat[i].ins);
            }
        }
        ins_pending = true;
        return 0.6;
    case BE_PEEK:
        say_msg(e->a ? "Dealer has blackjack." : "Dealer checks for blackjack. No.", 2);
        if (nd > 1) { vc_to(&dealer[1], now, dealer_x(1), 170, -0.06f, 0, 0.2f); vc_to(&dealer[1], now + 0.0, dealer_x(1), 176, 0, 0.45f, 0.2f); }
        return 0.9;
    case BE_INSURE_RESULT:
        if (e->a) fly_add(fly, e->amt, TRAY_X, TRAY_Y, at[e->seat].fx, at[e->seat].fy, now, 0.45f, &s->bank);
        s->ins = 0;
        if (e->seat == HUMAN) say_msg(e->a ? "Insurance pays 2 to 1." : "No blackjack. Insurance loses.", 2.4);
        return 0.4;
    case BE_MOVE:
        snprintf(s->label, sizeof s->label, "%s", (const char *[]){"Hit", "Stand", "Double down", "Split", "Surrender"}[e->a]);
        s->label_until = now + 1.2;
        if (e->a == BJ_DOUBLE) {
            bet_xy(e->seat, e->hand, &x, &y);
            s->bank -= e->amt;
            fly_add(fly, e->amt, at[e->seat].fx, at[e->seat].fy, x, y, now, 0.3f, &h->bet);
            snd_play(S_CHIP, 0.8f, x);
            return 0.5;
        }
        if (e->a == BJ_STAND) snd_play(S_FOLD, 0.25f, at[e->seat].x);
        return e->a == BJ_STAND ? 0.35 : 0.25;
    case BE_SPLIT:
        memmove(h + 2, h + 1, sizeof *h * (size_t)(s->nh - e->hand - 1));
        s->nh++;
        h[1] = (VHand){.n = 1, .bet = e->amt};
        h[1].c[0] = h->c[1];
        h->n = 1;
        s->bank -= e->amt;
        snprintf(s->label, sizeof s->label, "Split"); s->label_until = now + 1.2;
        relayout(e->seat);
        snd_play(S_CHIP, 0.8f, at[e->seat].x);
        return 0.6;
    case BE_REVEAL:
        if (nd > 1) { dealer[1].card = e->card; dealer[1].flip = now + 0.05; }
        snd_play(S_FLIP, 0.9f, 800);
        return 0.8;
    case BE_RESULT: {
        static const char *word[] = {"", "Lose", "Bust", "Push", "Win", "Blackjack!", "Surrender"};
        BjResult r = (BjResult)e->a;
        int64_t bet = h->bet, net = e->amt - bet;
        if (net > 0) snprintf(h->res, sizeof h->res, "%s +%s", word[r], money(net));
        else if (r == BR_PUSH || r == BR_BUST) snprintf(h->res, sizeof h->res, "%s", word[r]);
        else snprintf(h->res, sizeof h->res, "%s %s", word[r], money(net));
        h->res_c = net > 0 ? 0xff1f7a45 : net == 0 ? 0xff4a4e58 : 0xff8c2430;
        h->done = true;
        bet_xy(e->seat, e->hand, &x, &y);
        h->bet = 0;
        if (e->amt < bet) { fly_add(fly, bet - e->amt, x, y, TRAY_X, TRAY_Y, now, 0.45f, NULL); snd_play(S_RAKE, 0.45f, x); }
        if (net > 0) { fly_add(fly, net, TRAY_X, TRAY_Y, x + 34, y, now, 0.4f, NULL); snd_play(S_CHIPS, 0.8f, x); }
        if (e->amt > 0) fly_add(fly, e->amt, x, y, at[e->seat].fx, at[e->seat].fy, now + 0.75, 0.4f, &s->bank);
        s->mood = net > 0 ? MOOD_HAPPY : net < 0 ? MOOD_GRIM : MOOD_CALM; s->mood_until = now + 3.5;
        if (net) s->streak = net > 0 ? (s->streak > 0 ? s->streak + 1 : 1) : (s->streak < 0 ? s->streak - 1 : -1);
        if (r == BR_BUST) speak(e->seat, SAY_BJ_BUST, 0.14f);
        else if (net > 0) speak(e->seat, SAY_BJ_WIN, r == BR_BLACKJACK ? 0.5f : 0.08f);
        else if (net < 0) speak(e->seat, SAY_DEALER, 0.08f);
        if (e->seat == HUMAN) {
            me.bj_hands++; me.bj_won += net > 0; me.bj_naturals += r == BR_BLACKJACK;
            if (r == BR_BLACKJACK) snd_play(S_WIN, 0.8f, 800);
        }
        return 0.4;
    }
    case BE_CUTCARD: say_msg("Cut card. Last round of this shoe.", 2.5); return 0.2;
    case BE_END:
        if (B.nd > 2 || nd > 1) {
            int d = bj_total(B.d, B.nd, NULL);
            if (d > 21) snprintf(t, sizeof t, "Dealer busts with %d", d); else snprintf(t, sizeof t, "Dealer has %d", d);
            say_msg(t, 2.4);
        }
        settled = true;
        me.bankroll = B.s[HUMAN].bank; me.on_table = 0;
        me.net_bj += me.bankroll - start_bank;
        app_save();
        return 2.6;
    }
    return 0;
}

static void clear_table(void)
{
#ifdef CARDEM_CHECK
    extern int check_fails;
    for (int i = 0; i < BJ_SEATS; i++) if (seat[i].who != -2) {
        int64_t shown = seat[i].bank;
        for (int k = 0; k < NFLY; k++) if (fly[k].on && fly[k].into == &seat[i].bank) shown += fly[k].amt;
        if (shown != B.s[i].bank) check_fails++;
    }
#endif
    int n = 0;
    for (int i = 0; i < BJ_SEATS; i++) for (int j = 0; j < seat[i].nh; j++) n += seat[i].h[j].n;
    if (n + nd) snd_play(S_FOLD, 0.7f, BIN_X);
    bin_full += (float)(n + nd) / SHOE;
    /* keep the cards visible while they slide away */
    for (int i = 0; i < nd; i++) { dealer[i].gone = true; vc_to(&dealer[i], now, BIN_X, BIN_Y, 0.5f, 0, 0.45f); }
    for (int i = 0; i < BJ_SEATS; i++) for (int j = 0; j < seat[i].nh; j++) {
        seat[i].h[j].res[0] = 0;
        for (int k = 0; k < seat[i].h[j].n; k++) { VCard *v = &seat[i].h[j].c[k]; v->gone = true; vc_to(v, now, BIN_X, BIN_Y, 0.5f, 0, 0.45f); }
    }
}

static bool clearing;
static void deal_now(void)
{
    last_bet = my_bet;
    start_bank = me.bankroll;
    B.s[HUMAN].bank = me.bankroll; B.s[HUMAN].bet = my_bet;
    seat[HUMAN].nh = 1; seat[HUMAN].h[0] = (VHand){.bet = my_bet};
    seat[HUMAN].bank = me.bankroll - my_bet;
    for (int i = 0; i < NFLY; i++) if (fly[i].on) { fly[i].on = false; if (fly[i].into) *fly[i].into += fly[i].amt; }
    if (!bj_deal(&B)) return;
    betting = settled = false; clearing = false;
    msg_until = 0;
    me.bankroll = B.s[HUMAN].bank;    /* what remains if the app is closed now */
    app_save();
    wait_until = now + 0.3;
}

void bjt_update(double dt)
{
    now += dt * speed_factor() * (skipping ? 8 : 1);
    fly_step(fly, now);
    for (int i = 0; i < BJ_SEATS; i++) if (now > seat[i].blink + 0.13 && rng_f(&fun) < (float)dt * 0.3f) seat[i].blink = now;
    if (betting) return;
    while (now >= wait_until) {
        BEvent e;
        if (clearing) { clearing = false; place_bets(); return; }
        if (bj_event(&B, &e)) {
            wait_until = now + play(&e);
            if (e.type == BE_END) { ui.changed = true; }
            continue;
        }
        if (B.phase == BP_BET) { clear_table(); clearing = true; wait_until = now + 0.5; return; }
        if (B.phase == BP_INSURANCE) { skipping = false; return; }
        if (B.seat == HUMAN) {
            skipping = false;
            if (!asked) { asked = true; snd_play(S_TURN, 0.5f, 800); }
            return;
        }
        if (!decided) {
            const Character *c = &cast[seat[B.seat].who];
            plan = bj_basic(&B);
            /* Recreational players know most of the book, not all of it. */
            if (rng_f(&fun) < (c->tier == 0 ? 0.13f : c->tier == 1 ? 0.04f : 0)) {
                int t = bj_total(B.s[B.seat].h[B.hand].c, B.s[B.seat].h[B.hand].n, NULL);
                plan = t >= 12 && t <= 16 ? (plan == BJ_HIT ? BJ_STAND : BJ_HIT) : t < 12 ? BJ_HIT : BJ_STAND;
            }
            act_at = now + 0.5 + rng_f(&fun) * 0.9;
            decided = true;
        }
        if (now < act_at) return;
        decided = false;
        bj_move(&B, plan);
    }
}

/* ---- drawing ------------------------------------------------------------- */

static void total_badge(const VCard *v, int n, float x, float y)
{
    Card c[22]; int k = 0;
    for (int i = 0; i < n; i++) if (v[i].on && v[i].up) c[k++] = v[i].card;
    if (!k) return;
    bool soft;
    int t = bj_total(c, k, &soft);
    char s[32];
    if (soft && t < 21 && k > 1) snprintf(s, sizeof s, "%d / %d", t - 10, t); else snprintf(s, sizeof s, "%d", t);
    pill(x, y, s, 0xe0101216, 0xffffffff, 1);
}

static void mv(BjMove m)
{
    bj_move(&B, m);
    asked = B.seat == HUMAN;
    me.bankroll = B.s[HUMAN].bank;
    app_save();
}

void bjt_draw(void)
{
    draw_shoe(SHOE_X, SHOE_Y, 1 - (float)B.pos / SHOE);
    draw_discards(BIN_X, BIN_Y, bin_full > 1 ? 1 : bin_full);
    for (int i = 0; i < BJ_SEATS; i++) {
        p_ring(at[i].x, at[i].y, 40, 2); p_fill(solid(0x90ecd08a));
        if (i == HUMAN) { p_ring(at[i].x, at[i].y, 45, 1.2f); p_fill(solid(0x60ecd08a)); }
    }
    for (int i = 0; i < nd; i++) vc_draw(&dealer[i], now, 1);
    if (!betting && !clearing && nd) total_badge(dealer, nd, 754 - 70, 176);

    for (int i = 0; i < BJ_SEATS; i++) {
        Seat *s = &seat[i];
        if (s->who == -2 && !s->nh) continue;
        bool turn = !betting && B.phase == BP_PLAY && B.seat == i && B.ev_head == B.ev_tail;
        for (int j = 0; j < s->nh; j++) {
            VHand *h = &s->h[j];
            float x, y, bx, by;
            hand_xy(i, j, &x, &y); bet_xy(i, j, &bx, &by);
            float hh = card_h(i);
            if (turn && B.hand == j && h->n) {
                float gw = hh * 0.72f + 26 + (float)(h->n - 1) * hh * 0.2f;
                p_rrect(x - gw / 2 + (float)(h->n - 2) * hh * 0.1f, y - hh / 2 - 14 - (float)(h->n - 1) * hh * 0.09f, gw, hh + 28 + (float)(h->n - 1) * hh * 0.1f, 14);
                p_stroke(3, solid(alpha(0xffffe08a, 0.55f + 0.35f * sinf((float)ui.t * 5))));
            }
            if (h->bet > 0) {
                draw_chips(h->bet, bx, by, 40);
                text(F_UIB, 16, bx, by + (i == HUMAN ? 60 : 58), CENTER, 0xffffffff, money(h->bet));
            }
            for (int k = 0; k < h->n; k++) vc_draw(&h->c[k], now, 1);
            if (!clearing && !betting && h->n) {
                if (!h->res[0]) total_badge(h->c, h->n, x - hh * 0.36f - 16, y + hh * 0.5f - 6);
                else pill(x, y + hh * 0.5f + (i == HUMAN ? 6 : 4), h->res, h->res_c, 0xffffffff, 1);
            }
        }
        if (s->ins > 0) { draw_chips(s->ins, at[i].x + (i == HUMAN ? 110 : 0) + (800 - at[i].x) * 0.1f, at[i].y - 36, 30); }
        if (s->who == -2) continue;
        if (i != HUMAN) {
            if (turn) { p_ring(at[i].fx, at[i].fy, 50, 3); p_fill(solid(alpha(0xffffe08a, 0.6f + 0.4f * sinf((float)ui.t * 5)))); }
            draw_shadow(at[i].fx, at[i].fy + 5, 86, 86, 43, 10, 0.6f);
            draw_face(&cast[s->who].look, s->who, now < s->mood_until ? s->mood : MOOD_CALM, now < s->blink + 0.13, at[i].fx, at[i].fy, 45, 1);
            plate(at[i].fx, at[i].fy + 66, 140, cast[s->who].name, money(s->bank), turn, 1);
        } else plate(800, 716, 200, "You", money(betting ? me.bankroll - my_bet : s->bank), turn, 1);
        if (now < s->label_until) pill(at[i].fx, i == HUMAN ? 766 : at[i].fy - 60, s->label, 0xff8a5c14, 0xffffffff, 1);
    }
    if (betting && my_bet > 0) { draw_chips(my_bet, 800, 604, 40); text(F_UIB, 16, 800, 664, CENTER, 0xffffffff, money(my_bet)); }
    fly_draw(fly, now, 36);
    for (int i = 0; i < BJ_SEATS; i++) if (seat[i].who >= 0 && now < seat[i].say_until) {
        float a = (float)(seat[i].say_until - now) * 3;
        bubble(at[i].fx, at[i].fy - 72, seat[i].say, a > 1 ? 1 : a, 0);
    }
    if (now < msg_until && message[0]) {
        float w = text_width(F_SERIFB, 21, message) + 46;
        fill_rrect(800 - w / 2, 258, w, 40, 20, solid(0xe8101216));
        p_rrect(800 - w / 2, 258, w, 40, 20); p_stroke(1.4f, solid(0xffd9b764));
        text(F_SERIFB, 21, 800, 285, CENTER, 0xfffbe6b0, message);
    }

    if (button(24, 20, 130, 42, "Leave", B_DARK, 0, true)) { ask_leave(); return; }
    if (button(1446, 20, 130, 42, "Settings", B_DARK, 0, true)) open_settings();

    if (betting) {
        static const int64_t small[5] = {500, 2500, 10000, 50000, 100000}, big[5] = {10000, 50000, 100000, 500000, 2500000};
        const int64_t *v = lo >= 10000 ? big : small;
        int n = lo >= 10000 ? 4 : 4;
        for (int i = 0; i < n; i++) {
            float x = 480 + (float)i * 78;
            bool can = my_bet + v[i] <= hi && my_bet + v[i] <= me.bankroll, over_it = can && hot(x - 34, 794, 68, 68);
            draw_shadow(x, 834, 60, 44, 22, 8, 0.6f);
            draw_chip(v[i], x, 828 - (over_it ? 4 : 0), 66);
            if (!can) { p_ellipse(x, 828, 35, 26); p_fill(solid(0x90101216)); }
            if (can && ((ui.clicked && over_it) || (!ui.blocked && ui.key == '1' + i))) {
                my_bet += v[i]; ui.clicked = false; ui.key = 0; ui.changed = true;
                snd_play(S_CHIP, 0.8f, x);
            }
        }
        if (button(790, 802, 110, 50, "Clear", B_DARK, 'X', my_bet > 0)) my_bet = 0;
        bool ok = my_bet >= lo && my_bet <= me.bankroll;
        if (button(912, 796, 210, 62, "Deal", B_GOLD, K_SPACE, ok)) { deal_now(); return; }
        char t[80];
        if (me.bankroll < lo) snprintf(t, sizeof t, "You need at least %s to play here.", money(lo));
        else if (my_bet < lo) snprintf(t, sizeof t, "Place your bet. The minimum is %s.", money(lo));
        else snprintf(t, sizeof t, "Click chips to raise your bet, or deal.");
        text(F_UI, 17, 800, 772, CENTER, 0xffe5dcc4, t);
        return;
    }
    if (my_insurance()) {
        bool nat = bj_total(B.s[HUMAN].h[0].c, 2, NULL) == 21;
        int64_t cost = B.s[HUMAN].bet / 2;
        char t[64];
        textf(F_UI, 18, 800, 774, CENTER, 0xffe5dcc4, nat ? "You have blackjack. Insuring it guarantees even money." : "The dealer shows an ace. Insurance pays 2 to 1.");
        snprintf(t, sizeof t, "Insure for %s", money(cost));
        if (button(570, 800, 220, 58, t, B_DARK, 'Y', B.s[HUMAN].bank >= cost)) {
            bj_insure(&B, HUMAN, true);
            fly_add(fly, cost, at[HUMAN].fx, at[HUMAN].fy, 910, 556, now, 0.3f, &seat[HUMAN].ins);
            seat[HUMAN].bank -= cost; me.bankroll = B.s[HUMAN].bank;
            snd_play(S_CHIP, 0.8f, 800);
            wait_until = now + 0.5;
            app_save();
        }
        if (button(810, 800, 220, 58, "No insurance", B_GOLD, 'N', true)) bj_insure(&B, HUMAN, false);
        if (me.coach) text(F_UIB, 17, 800, 884, CENTER, 0xffa8e6bc, "Coach: decline. Insurance loses money over time.");
        return;
    }
    if (my_turn()) {
        static const struct { const char *name; BjMove m; int key; int style; } b[5] = {
            {"Hit", BJ_HIT, 'H', B_GREEN}, {"Stand", BJ_STAND, 'S', B_RED}, {"Double", BJ_DOUBLE, 'D', B_GOLD},
            {"Split", BJ_SPLIT, 'P', B_GOLD}, {"Surrender", BJ_SURRENDER, 'U', B_DARK}};
        for (int i = 0; i < 5; i++)
            if (button(415 + (float)i * 156, 790, 146, 60, b[i].name, b[i].style, b[i].key, bj_can(&B, b[i].m))) { mv(b[i].m); return; }
        if (me.coach) {
            BjMove m = bj_basic(&B);
            textf(F_UIB, 18, 800, 880, CENTER, 0xffa8e6bc, "Coach: %s", (const char *[]){"hit", "stand", "double down", "split", "surrender"}[m]);
        }
        return;
    }
    bool waiting_done = B.phase == BP_BET || (B.phase == BP_PLAY && B.seat > HUMAN);
    if (waiting_done && !skipping && !clearing) {
        if (button(700, 800, 200, 50, "Skip", B_DARK, K_SPACE, true)) { skipping = true; snd_muted = true; }
    }
}
