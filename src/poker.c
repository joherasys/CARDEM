/* The hold'em table: plays engine events back at a human pace. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ui.h"

#define HUMAN 0
#define CARD_H 96
#define HERO_H 150
static const struct { float x, y, px, py, cx, cy, bx, by, dx, dy; int bub; } at[SEATS] = {
    /* portrait     plate       cards       bet         button */
    {800, 655,    800, 763,   800, 655,   800, 548,   948, 606, 0},
    {262, 590,    262, 662,   392, 560,   482, 492,   392, 640, 0},
    {222, 222,    222, 294,   352, 262,   470, 312,   330, 356, 0},
    {760, 72,     760, 142,   885, 118,   760, 208,   655, 150, 1},
    {1378, 222,   1378, 294,  1248, 262,  1130, 312,  1270, 356, 0},
    {1338, 590,   1338, 662,  1208, 560,  1118, 492,  1208, 640, 0}};
#define DECK_X 1060.0f
#define DECK_Y 160.0f
#define MUCK_X 1145.0f
#define MUCK_Y 178.0f
#define POT_X 800.0f
#define POT_Y 472.0f

typedef struct {
    int who;                          /* cast index, -1 for you, -2 for empty */
    int64_t stack, bet;               /* as shown, which may lag behind the engine */
    VCard hole[2];
    char label[96]; double label_until;
    char say[80]; double say_until;
    int mood; double mood_until, blink;
    float tilt;
    int hands_here, place;
    bool folded, lit;
    int64_t before;
} Seat;

static Holdem H;
static Seat seat[SEATS];
static VCard board[5], burnt;
static Fly fly[NFLY];
static int64_t pot, buyin, tour_entry;
static double now, wait_until, act_at, next_hand, box_at;      /* box_at: let the last hand be seen first */
static bool tour, decided, over, bust, topup, auto_fold, skipping, between, shown_mine, muck_any;
static int level, blind_lv, lvl_hands, best_mask_ok, turn_seen;
static Decision plan;
static char message[160];
static uint32_t win_score;
static unsigned best_mask; static int best_seat;
static float bet_pos;
static int64_t bet_to;
static bool typing;
static struct { int hand, nboard, live; float eq; } coach;
static char result[120], result2[120];
static bool prize;

static const int64_t levels[][2] = {{10, 20}, {15, 30}, {25, 50}, {50, 100}, {75, 150}, {100, 200}, {150, 300}, {200, 400}, {300, 600}, {500, 1000}, {1000, 2000}};
#define NLEVELS (int)(sizeof levels / sizeof *levels)
#define LEVEL_HANDS 8

static const char *amt(int64_t c) { return chips_text(c, !tour); }

static void speak(int s, int what, float chance)
{
    if (seat[s].who < 0 || rng_f(&fun) > chance) return;
    snprintf(seat[s].say, sizeof seat[s].say, "%s", cast_line(seat[s].who, what, &fun));
    seat[s].say_until = now + 3.4;
}
static void label(int s, const char *t) { snprintf(seat[s].label, sizeof seat[s].label, "%s", t); seat[s].label_until = now + 2.6; }
static void feel(int s, int mood) { seat[s].mood = mood; seat[s].mood_until = now + 4; }

static int newcomer(void)
{
    int want = level == 0 ? (rng_f(&fun) < 0.75f ? 0 : 1) : level == 1 ? (rng_f(&fun) < 0.45f ? 0 : 1)
             : level == 2 ? (rng_f(&fun) < 0.65f ? 1 : 2) : (rng_f(&fun) < 0.2f ? 1 : 2);
    for (int tries = 0; tries < 400; tries++) {
        int c = rng_int(&fun, NCAST);
        bool used = cast[c].tier != want && tries < 200;
        for (int i = 0; i < SEATS; i++) if (seat[i].who == c) used = true;
        if (!used) return c;
    }
    return 0;
}

static void sit(int s, int who, int64_t stack)
{
    memset(&seat[s], 0, sizeof seat[s]);
    seat[s].who = who; seat[s].stack = stack;
    memset(&H.s[s], 0, sizeof H.s[s]);
    H.s[s].used = true; H.s[s].stack = stack;
}

static void open_table(void)
{
    now = 0; wait_until = 0.6; next_hand = 0.8; pot = 0;
    decided = over = bust = topup = auto_fold = skipping = shown_mine = prize = false;
    box_at = 0; between = true; message[0] = 0; result[0] = result2[0] = 0; best_mask_ok = 0;
    memset(board, 0, sizeof board); memset(fly, 0, sizeof fly); memset(&burnt, 0, sizeof burnt); memset(&coach, 0, sizeof coach);
    for (int i = 0; i < SEATS; i++) seat[i].who = -2;
}

void poker_cash(int64_t sb, int64_t bb, int64_t buy, int lvl)
{
    he_init(&H, sb, bb, false);
    tour = false; level = lvl; buyin = buy;
    open_table();
    sit(HUMAN, -1, buy);
    for (int i = 1; i < SEATS; i++) {
        sit(i, newcomer(), bb * (50 + rng_int(&fun, 130)));
        speak(i, SAY_HELLO, 0.3f);
    }
}
void poker_tour(int64_t entry, int lvl)
{
    he_init(&H, levels[0][0] * CHIP, levels[0][1] * CHIP, true);
    tour = true; tour_entry = entry; level = lvl; lvl_hands = blind_lv = 0;
    open_table();
    level = lvl + 1;                  /* a little tougher than the same cash table */
    sit(HUMAN, -1, 1500 * CHIP);
    for (int i = 1; i < SEATS; i++) { sit(i, newcomer(), 1500 * CHIP); speak(i, SAY_HELLO, 0.3f); }
}

bool poker_at_risk(void)
{
    if (tour) return !over;
    return H.playing && H.s[HUMAN].dealt && !H.s[HUMAN].folded && H.s[HUMAN].total > 0;
}
void poker_leave(void)
{
    if (!tour) {
        me.bankroll += H.s[HUMAN].stack;
        if (!between) me.net_cash += H.s[HUMAN].stack - seat[HUMAN].before;
    }
    me.on_table = 0;
    H.playing = false;
    H.s[HUMAN].stack = 0;
    over = true;
    snd_muted = false;
}
static bool my_turn(void) { return H.playing && H.to_act == HUMAN && H.ev_head == H.ev_tail && now >= wait_until && !over; }
bool poker_busy(void)
{
    if (my_turn()) return now < seat[HUMAN].label_until;
    return (!over && !bust) || now < box_at;
}
void poker_background(Bmp *b) { bg_poker(b); }

/* ---- playing back what happened ------------------------------------------ */

static void to_muck(int s)
{
    for (int k = 0; k < 2; k++) if (seat[s].hole[k].on) {
        VCard *v = &seat[s].hole[k];
        if (s == HUMAN) { v->h = CARD_H; }
        v->up = false; v->flip = 0;
        vc_to(v, now, MUCK_X + rng_f(&fun) * 14 - 7, MUCK_Y + rng_f(&fun) * 10 - 5, rng_f(&fun) * 2 - 1, (float)k * 0.05f, 0.38f);
        v->gone = true;
    }
    muck_any = true;
    snd_play(S_FOLD, 0.6f, at[s].x);
}

static void show_cards(int s)
{
    for (int k = 0; k < 2; k++) if (seat[s].hole[k].on && !seat[s].hole[k].up) {
        seat[s].hole[k].card = H.s[s].hole[k];
        seat[s].hole[k].flip = now + 0.05 + k * 0.12;
    }
    snd_play(S_FLIP, 0.8f, at[s].x);
}

static void name_hand(int s)
{
    Card c[7] = {H.s[s].hole[0], H.s[s].hole[1]};
    char t[48];
    memcpy(c + 2, H.board, 5);
    hand_name(eval_cards(c, 7), t, sizeof t);
    if (t[0] == 'a' && t[1] == ' ') memmove(t, t + 2, strlen(t + 2) + 1);
    t[0] = (char)(t[0] >= 'a' && t[0] <= 'z' ? t[0] - 32 : t[0]);
    label(s, t);
    seat[s].label_until = now + 6;
}

static double play(const HEvent *e)   /* returns how long to wait before the next event */
{
    Seat *s = e->seat >= 0 ? &seat[e->seat] : NULL;
    float x = e->seat >= 0 ? at[e->seat].x : 800;
    char t[80];
    switch (e->type) {
    case HE_BLIND:
        s->stack -= e->amt;
        fly_add(fly, e->amt, at[e->seat].px, at[e->seat].py - 40, at[e->seat].bx, at[e->seat].by, now, 0.3f, &s->bet);
        label(e->seat, e->a ? "Big blind" : "Small blind");
        snd_play(S_CHIP, 0.6f, x);
        return e->a ? 0.55 : 0.3;
    case HE_HOLE: {
        VCard *v = &s->hole[e->a];
        bool mine = e->seat == HUMAN;
        float h = mine ? HERO_H : CARD_H, off = mine ? 57.0f : 27.0f, side = e->a ? 1.0f : -1.0f;
        vc_put(v, mine ? e->card : NOCARD, false, DECK_X, DECK_Y, -3.0f, h);
        vc_to(v, now, at[e->seat].cx + side * off, at[e->seat].cy, side * (mine ? 0.035f : 0.07f), 0, 0.3f);
        if (mine) v->flip = now + 0.34;
        snd_play(S_DEAL, 0.65f, x);
        return 0.13;
    }
    case HE_ACT:
        switch (e->a) {
        case ACT_FOLD:
            s->folded = true; label(e->seat, "Folds"); to_muck(e->seat);
            if (H.nboard >= 3 || H.raises) speak(e->seat, SAY_FOLD, 0.07f);
            return 0.35;
        case ACT_CHECK: label(e->seat, "Checks"); snd_play(S_KNOCK, 0.7f, x); return 0.4;
        case ACT_CALL: snprintf(t, sizeof t, e->allin ? "All-in, %s" : "Calls %s", amt(e->allin ? e->to : e->amt)); break;
        case ACT_BET: snprintf(t, sizeof t, e->allin ? "All-in, %s" : "Bets %s", amt(e->to)); break;
        default: snprintf(t, sizeof t, e->allin ? "All-in, %s" : "Raises to %s", amt(e->to)); break;
        }
        label(e->seat, t);
        if (e->allin) seat[e->seat].label_until = now + 1e6;
        s->stack -= e->amt;
        fly_add(fly, e->amt, at[e->seat].px, at[e->seat].py - 40, at[e->seat].bx, at[e->seat].by, now, 0.32f, &s->bet);
        snd_play(e->amt >= H.bb * 4 ? S_CHIPS : S_CHIP, 0.8f, x);
        if (e->a >= ACT_BET) speak(e->seat, SAY_RAISE, e->allin ? 0.35f : 0.06f);
        return e->allin ? 0.8 : 0.45;
    case HE_REFUND:
        s->bet -= e->amt;
        fly_add(fly, e->amt, at[e->seat].bx, at[e->seat].by, at[e->seat].px, at[e->seat].py - 40, now, 0.35f, &s->stack);
        snd_play(S_CHIP, 0.6f, x);
        return 0.4;
    case HE_GATHER:
        for (int i = 0; i < SEATS; i++) if (seat[i].bet > 0) {
            fly_add(fly, seat[i].bet, at[i].bx, at[i].by, POT_X, POT_Y, now, 0.42f, &pot);
            seat[i].bet = 0;
        }
        snd_play(S_RAKE, 0.7f, 800);
        return 0.6;
    case HE_BURN:
        vc_put(&burnt, NOCARD, false, DECK_X, DECK_Y, 0, CARD_H);
        vc_to(&burnt, now, MUCK_X, MUCK_Y, 0.4f, 0, 0.25f);
        burnt.gone = true; muck_any = true;
        snd_play(S_DEAL, 0.4f, DECK_X);
        return H.tabled ? 1.1 : 0.3;
    case HE_BOARD: {
        VCard *v = &board[e->a];
        vc_put(v, e->card, false, DECK_X, DECK_Y, -2.5f, 130);
        vc_to(v, now, 800 + ((float)e->a - 2) * 103, 350, 0, 0, 0.32f);
        v->flip = now + (e->a < 3 ? 0.42 : 0.38);
        snd_play(S_DEAL, 0.7f, 800);
        return e->a < 2 ? 0.2 : 0.9;
    }
    case HE_SHOW:
        s->label_until = 0;
        if (e->seat != HUMAN) show_cards(e->seat);
        if (e->seat == HUMAN) shown_mine = true;
        if (H.nboard == 5 && !H.tabled) name_hand(e->seat);
        return 0.75;
    case HE_MUCK:
        label(e->seat, "Mucks"); s->label_until = now + 5;
        if (e->seat != HUMAN) to_muck(e->seat);
        return 0.4;
    case HE_RAKE:
        pot -= e->amt;
        fly_add(fly, e->amt, POT_X, POT_Y, 970, 90, now, 0.4f, NULL);
        return 0.35;
    case HE_WIN: {
        if (e->score) {
            hand_name(e->score, t, sizeof t);
            name_hand(e->seat);
            Card c[7] = {H.s[e->seat].hole[0], H.s[e->seat].hole[1]};
            memcpy(c + 2, H.board, 5);
            best_mask = best_five(c, 7); best_seat = e->seat; best_mask_ok = 1;
            win_score = e->score;
        }
        const char *who = e->seat == HUMAN ? "You win" : cast[s->who].name;
        const char *verb = e->seat == HUMAN ? "" : " wins", *side = e->to > 1 ? (e->a ? " side pot" : " main pot") : "";
        if (e->score) snprintf(message, sizeof message, "%s%s %s%s with %s", who, verb, amt(e->amt), side, t);
        else snprintf(message, sizeof message, "%s%s %s", who, verb, amt(e->amt));
        s->lit = true;
        pot -= e->amt;
        if (pot < 0) pot = 0;
        fly_add(fly, e->amt, POT_X, POT_Y, at[e->seat].px, at[e->seat].py - 40, now + (e->score ? 0.7 : 0.15), 0.5f, &s->stack);
        snd_play(S_CHIPS, 0.9f, x);
        feel(e->seat, MOOD_HAPPY);
        return e->score ? 1.6 : 0.8;
    }
    case HE_END: return 0.1;
    }
    return 0;
}

static void finish_tour(int place)
{
    static const char *nth[] = {"", "first", "second", "third", "fourth", "fifth", "sixth"};
    int64_t win = place == 1 ? tour_entry * 6 * 65 / 100 : place == 2 ? tour_entry * 6 * 35 / 100 : 0;
    me.bankroll += win; me.net_tour += win;
    me.tour_wins += place == 1; me.tour_cashes += place <= 2;
    over = true; prize = win > 0; box_at = now + 3 * speed_factor();
    snprintf(result, sizeof result, place == 1 ? "You won the tournament!" : "You finished %s.", nth[place]);
    if (win) snprintf(result2, sizeof result2, "Prize: %s", money(win));
    else snprintf(result2, sizeof result2, "The top two places are paid.");
    snd_muted = false;
    if (win) snd_play(S_WIN, 1, 800);
    app_save();
}

static void hand_over(void)
{
#ifdef CARDEM_CHECK
    extern int check_fails;           /* what was shown must equal what the rules engine says */
    for (int i = 0; i < SEATS; i++) if (H.s[i].used) {
        int64_t shown = seat[i].stack + seat[i].bet;
        for (int k = 0; k < NFLY; k++) if (fly[k].on && (fly[k].into == &seat[i].stack || fly[k].into == &seat[i].bet)) shown += fly[k].amt;
        if (shown != H.s[i].stack) check_fails++;
    }
#endif
    int order[SEATS], n = 0, left = 0;
    for (int i = 0; i < SEATS; i++) if (H.s[i].used) {
        Seat *s = &seat[i];
        s->stack = H.s[i].stack; s->bet = 0;
        if (H.s[i].stack > 0) left++;
        else order[n++] = i;
        if (!H.s[i].dealt) continue;
        s->hands_here++;
        int64_t d = H.s[i].stack - s->before;
        if (s->who < 0) continue;
        float skill = cast[s->who].st.skill;
        s->tilt *= 0.88f;
        if (d < -H.bb * 25) { s->tilt += (1 - skill) * 0.6f; if (s->tilt > 1) s->tilt = 1; feel(i, MOOD_GRIM); speak(i, H.s[i].stack ? SAY_LOSE : SAY_BUST, 0.6f); }
        else if (d > H.bb * 20) speak(i, SAY_WIN, 0.45f);
        else if (d > H.bb * 4 && !win_score) speak(i, SAY_STEAL, 0.15f);
    }
    HSeat *m = &H.s[HUMAN];
    if (m->dealt) {
        int64_t d = m->stack - seat[HUMAN].before;
        if (!tour) { me.hands++; me.net_cash += d; me.on_table = m->stack; }
        else me.hands++;
        if (d > 0) {
            me.hands_won++;
            int64_t won = he_pot(&H);
            if (!tour && won > me.big_pot) me.big_pot = won;
        }
        app_save();
    }
    if (tour) {
        /* Several can go out in one hand: whoever had more chips places higher. */
        for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++)
            if (seat[order[b]].before < seat[order[a]].before) { int t = order[a]; order[a] = order[b]; order[b] = t; }
        for (int a = 0; a < n; a++) {
            seat[order[a]].place = left + n - a;
            H.s[order[a]].used = false;
            if (order[a] == HUMAN) finish_tour(left + n - a);
        }
        if (left == 1 && H.s[HUMAN].used) finish_tour(1);
    } else if (m->stack == 0) { bust = true; box_at = now + 3 * speed_factor(); snd_muted = false; skipping = false; }
    between = true;
    next_hand = now + (win_score ? 3.6 : 2.0);
}

static void start_hand(void)
{
    for (int i = 0; i < SEATS; i++) {
        Seat *s = &seat[i];
        for (int k = 0; k < 2; k++) s->hole[k].on = false;
        s->folded = s->lit = false; s->label_until = 0;
        if (!tour && i != HUMAN && s->who >= 0) {
            bool broke = H.s[i].stack < H.bb * 5, rich = H.s[i].stack > H.bb * 260;
            if (broke && rng_f(&fun) < 0.6f) { H.s[i].stack = s->stack = H.bb * 100; label(i, "Buys more chips"); }
            else if (broke || (s->hands_here > 25 && rng_f(&fun) < (rich ? 0.10f : 0.015f))) {
                sit(i, newcomer(), H.bb * (60 + rng_int(&fun, 90)));
                H.s[i].waiting = true;    /* newcomers wait for the big blind */
                speak(i, SAY_HELLO, 0.8f);
            }
        }
    }
    if (tour) {
        if (++lvl_hands > LEVEL_HANDS) { lvl_hands = 1; blind_lv++; }
        int lv = blind_lv < NLEVELS ? blind_lv : NLEVELS - 1;
        if (H.bb != levels[lv][1] * CHIP) {
            H.sb = levels[lv][0] * CHIP; H.bb = levels[lv][1] * CHIP;
            snd_play(S_TURN, 0.8f, 800);
        }
    }
    if (topup) {
        int64_t add = buyin - H.s[HUMAN].stack;
        if (add > me.bankroll) add = me.bankroll;
        if (add > 0) { me.bankroll -= add; H.s[HUMAN].stack += add; seat[HUMAN].stack += add; me.on_table = H.s[HUMAN].stack; }
        topup = false;
        app_save();
    }
    for (int i = 0; i < SEATS; i++) { seat[i].before = H.s[i].stack; seat[i].stack = H.s[i].stack; seat[i].bet = 0; }
    for (int i = 0; i < 5; i++) board[i].on = false;
    pot = 0; message[0] = 0; win_score = 0; best_mask_ok = 0;
    decided = shown_mine = auto_fold = skipping = muck_any = between = false;
    snd_muted = false;
    if (!he_start(&H)) { between = true; next_hand = now + 1; return; }
    wait_until = now + 0.5;
    snd_play(S_SHUFFLE, 0.45f, DECK_X);
    if (!tour) me.on_table = H.s[HUMAN].stack;        /* chips in the pot are gone if you quit */
}

/* Record what you would leave with, so closing the app cannot undo a loss. */
static void bank_table(void) { if (!tour) { me.on_table = H.s[HUMAN].stack; app_save(); } }

static void act(Action a)
{
    he_act(&H, a);
    bank_table();
    typing = false;
}

void poker_update(double dt)
{
    dt *= speed_factor() * (skipping ? 14 : 1);
    now += dt;
    fly_step(fly, now);
    for (int i = 0; i < SEATS; i++) if (now > seat[i].blink + 0.13) if (rng_f(&fun) < (float)dt * 0.3f) seat[i].blink = now;
    if (over || bust) return;
    while (now >= wait_until) {
        HEvent e;
        if (he_event(&H, &e)) {
            double w = play(&e);
            wait_until = now + w;
            if (e.type == HE_END) { hand_over(); return; }
            continue;
        }
        if (between) {
            if (now >= next_hand) start_hand();
            return;
        }
        if (!H.playing) return;
        if (H.to_act == HUMAN) {
            skipping = false;
            int id = H.hands * 100 + H.nboard * 10 + H.raises;
            Legal l = he_legal(&H);
            if (auto_fold) { auto_fold = false; act((Action){l.to_call ? ACT_FOLD : ACT_CHECK, 0}); return; }
            if (turn_seen != id) {
                turn_seen = id;
                snd_play(S_TURN, 0.55f, 800);
                bet_to = l.min_to; bet_pos = 0;
            }
            return;
        }
        if (!decided) {
            BotView v;
            bot_view(&H, H.to_act, &v);
            plan = bot_decide(&v, &cast[seat[H.to_act].who].st, seat[H.to_act].tilt, &fun);
            act_at = now + plan.think;
            decided = true;
        }
        if (now < act_at) return;
        decided = false;
        he_act(&H, plan.act);
        if (!H.playing) bank_table();
    }
}

/* ---- drawing ------------------------------------------------------------- */

static void draw_seat(int i)
{
    Seat *s = &seat[i];
    if (s->who == -2) return;
    float x = at[i].x, y = at[i].y;
    bool turn = H.playing && H.to_act == i && H.ev_head == H.ev_tail && now >= wait_until;
    bool out = tour && !H.s[i].used, idle = out || H.s[i].waiting;
    float al = idle ? 0.45f : s->folded && !between ? 0.6f : 1;
    if (i != HUMAN) {
        if (turn || (s->lit && between)) {
            float p = 0.55f + 0.45f * sinf((float)ui.t * 5);
            p_ellipse(x, y, 57, 57); p_fill(radial(x, y, 57, 0xffffd873, alpha(0x00ffd873, 0)));
            if (turn) { p_ring(x, y, 53, 3); p_fill(solid(alpha(0xffffe9a8, p))); }
        }
        draw_shadow(x, y + 5, 92, 92, 46, 10, 0.6f * al);
        draw_face(&cast[s->who].look, s->who, now < s->mood_until ? s->mood : MOOD_CALM, now < s->blink + 0.13, x, y, 48, al);
    }
    char sub[40];
    if (out) snprintf(sub, sizeof sub, "Out, place %d", s->place);
    else if (H.s[i].waiting) snprintf(sub, sizeof sub, "Joining soon");
    else if (s->stack == 0 && !between && !s->folded && s->hole[0].on) snprintf(sub, sizeof sub, "All-in");
    else snprintf(sub, sizeof sub, "%s", amt(s->stack));
    plate(at[i].px, at[i].py, i == HUMAN ? 190 : 150, i == HUMAN ? "You" : cast[s->who].name, sub, turn || (s->lit && between), al);
    if (now < s->label_until) {
        bool strong = strchr("BRA", s->label[0]) && s->label[1] != 'i';
        pill(at[i].px, i == HUMAN ? 557 + 0 : at[i].py + 40, s->label, strong ? 0xff8a5c14 : 0xe0202329, 0xffffffff, 1);
    }
}

static void cards_of(int i)
{
    for (int k = 0; k < 2; k++) {
        VCard *v = &seat[i].hole[k];
        bool dim = best_mask_ok && between && v->on && v->up && !(i == best_seat && best_mask >> k & 1);
        vc_draw(v, now, dim ? 0.55f : 1);
    }
}

static int64_t snap_bet(float t, const Legal *l)
{
    /* The slider is gentle at the low end, where most bets are made. */
    double span = (double)(l->max_to - l->min_to), v = (double)l->min_to + span * pow(t, 1.8);
    int64_t unit = H.bb / 2 - H.bb / 2 % CHIP;
    if (unit < CHIP) unit = CHIP;
    int64_t r = ((int64_t)v + unit / 2) / unit * unit;
    if (t > 0.985f || r > l->max_to) r = l->max_to;
    return r < l->min_to ? l->min_to : r;
}
static void set_bet(int64_t v, const Legal *l)
{
    v -= v % CHIP;
    if (v < l->min_to) v = l->min_to;
    if (v > l->max_to) v = l->max_to;
    bet_to = v;
    bet_pos = l->max_to > l->min_to ? (float)pow((double)(v - l->min_to) / (double)(l->max_to - l->min_to), 1 / 1.8) : 1;
}

static void controls(void)
{
    Legal l = he_legal(&H);
    char t[64];
    const float y = 826, h = 58;
    if (button(980, y, 140, h, "Fold", B_RED, 'F', l.to_call > 0)) { act((Action){ACT_FOLD, 0}); return; }
    bool all = l.to_call == H.s[HUMAN].stack && l.to_call > 0;
    if (l.to_call) snprintf(t, sizeof t, all ? "All-in %s" : "Call %s", amt(l.to_call)); else snprintf(t, sizeof t, "Check");
    if (button(1130, y, 200, h, t, B_GREEN, 'C', true)) { act((Action){l.to_call ? ACT_CALL : ACT_CHECK, 0}); return; }
    if (!l.can_raise) return;
    snprintf(t, sizeof t, bet_to == l.max_to ? "All-in %s" : H.cur_bet ? "Raise to %s" : "Bet %s", amt(bet_to));
    if (button(1340, y, 240, h, t, B_GOLD, 'R', true)) { act((Action){ACT_RAISE, bet_to}); return; }

    if (slider(&bet_pos, 1145, 800, 420, &bet_pos)) bet_to = snap_bet(bet_pos, &l);
    int step = ui.wheel + (ui.key == K_UP || ui.key == K_RIGHT) - (ui.key == K_DOWN || ui.key == K_LEFT);
    if (step && !ui.blocked) { set_bet(bet_to + step * H.bb, &l); ui.changed = true; }
    if (ui.key >= '0' && ui.key <= '9' && !ui.blocked) {     /* type an exact amount */
        int64_t v = (typing ? bet_to : 0) * 10 + (ui.key - '0') * CHIP;
        if (v <= l.max_to) bet_to = v;
        typing = true; ui.changed = true;
    }
    int64_t p = he_pot(&H) + l.to_call;
    bool pre = H.nboard == 0;
    static const char *const names[2][4] = {{"\xc2\xbd pot", "\xc2\xbe pot", "Pot", "All-in"}, {"2.5x", "3x", "4x", "All-in"}};
    int64_t v[4] = {H.cur_bet + p / 2, H.cur_bet + p * 3 / 4, H.cur_bet + p, l.max_to};
    if (pre) { v[0] = H.cur_bet * 5 / 2; v[1] = H.cur_bet * 3; v[2] = H.cur_bet * 4; }
    for (int i = 0; i < 4; i++) if (button(1132 + (float)i * 112, 742, 104, 34, names[pre][i], B_DARK, 0, true)) { set_bet(v[i], &l); typing = false; }
}

static void draw_coach(void)
{
    const HSeat *m = &H.s[HUMAN];
    if (!H.playing || !m->dealt || m->folded || !seat[HUMAN].hole[1].up) return;
    int nb = 0;
    while (nb < 5 && board[nb].on && board[nb].up) nb++;
    if (nb != H.nboard) return;
    if (coach.hand != H.hands || coach.nboard != nb || coach.live != he_live(&H)) {
        BotView v;
        bot_view(&H, HUMAN, &v);
        coach.eq = bot_equity(&v, 0.8f, 5000, &fun);
        coach.hand = H.hands; coach.nboard = nb; coach.live = he_live(&H);
    }
    panel(24, 742, 420, 140, 0.88f);
    text(F_UIB, 15, 42, 768, LEFT, 0xfff3d489, "COACH");
    char t[64];
    if (nb >= 3) {
        Card c[7] = {m->hole[0], m->hole[1]};
        memcpy(c + 2, H.board, (size_t)nb);
        hand_name(eval_cards(c, nb + 2), t, sizeof t);
        textf(F_UI, 17, 42, 794, LEFT, 0xffffffff, "You have %s.", t);
    } else {
        float p = preflop_pct(m->hole[0], m->hole[1]);
        textf(F_UI, 17, 42, 794, LEFT, 0xffffffff, "A starting hand in the top %d%%.", (int)(p * 100) + 1);
    }
    textf(F_UI, 17, 42, 820, LEFT, 0xffffffff, "Chance to win: about %d%%", (int)(coach.eq * 100 + 0.5f));
    Legal l = he_legal(&H);
    if (my_turn() && l.to_call) {
        float need = (float)l.to_call / (float)(he_pot(&H) + l.to_call);
        textf(F_UI, 17, 42, 846, LEFT, 0xffffffff, "To call, you need %d%%.", (int)(need * 100 + 0.5f));
        bool ok = coach.eq > need;
        text(F_UIB, 17, 42, 870, LEFT, ok ? 0xff8fe0a8 : 0xffff9f8f, ok ? "The price is right for a call." : "The price is too high for a call.");
    } else textf(F_UI, 15, 42, 852, LEFT, 0xffb9b2a0, "An estimate, based on how they have bet so far.");
}

void poker_draw(void)
{
    /* dealer's corner: muck, deck */
    if (muck_any) for (int i = 0; i < 3; i++) draw_card(NOCARD, MUCK_X + (float)(i * 5 - 5), MUCK_Y + (float)(i * 3 - 3), CARD_H, 0.5f - (float)i * 0.45f, 1, 1);
    for (int i = 0; i < 4; i++) draw_card(NOCARD, DECK_X, DECK_Y - (float)i * 1.4f, CARD_H, 0, 1, 1);
    if (H.button >= 0 && H.hands) draw_dealer_button(at[H.button].dx, at[H.button].dy);

    for (int i = 0; i < 5; i++) {
        bool dim = best_mask_ok && between && !(best_mask >> (i + 2) & 1);
        vc_draw(&board[i], now, dim ? 0.55f : 1);
    }
    vc_draw(&burnt, now, 1);
    if (pot > 0) {
        draw_chips(pot, POT_X, POT_Y, 40);
        char t[48];
        snprintf(t, sizeof t, "Pot %s", amt(pot));
        pill(POT_X, POT_Y + 38, t, 0xb0101216, 0xfff5d584, 1);
    }
    for (int i = 0; i < SEATS; i++) if (seat[i].bet > 0) {
        draw_chips(seat[i].bet, at[i].bx, at[i].by, 36);
        text(F_UIB, 16, at[i].bx + (i == HUMAN ? 0 : 0), at[i].by + 34, CENTER, 0xffffffff, amt(seat[i].bet));
    }
    for (int i = 1; i < SEATS; i++) { cards_of(i); draw_seat(i); }
    cards_of(HUMAN);
    draw_seat(HUMAN);
    fly_draw(fly, now, 36);
    for (int i = 1; i < SEATS; i++) if (now < seat[i].say_until) {
        float a = (float)(seat[i].say_until - now) * 3;
        if (i == 3) bubble(at[i].x - 190, at[i].y - 8, seat[i].say, a > 1 ? 1 : a, 1);
        else bubble(at[i].x, at[i].y - 78, seat[i].say, a > 1 ? 1 : a, 0);
    }
    if (message[0]) {
        float w = text_width(F_SERIFB, 22, message) + 50;
        fill_rrect(800 - w / 2, 214, w, 42, 21, solid(0xe0101216));
        p_rrect(800 - w / 2, 214, w, 42, 21); p_stroke(1.4f, solid(0xffd9b764));
        text(F_SERIFB, 22, 800, 243, CENTER, 0xfffbe6b0, message);
    }

    /* frame of the screen */
    if (button(24, 20, 130, 42, "Leave", B_DARK, 0, true)) { ask_leave(); return; }
    if (button(1446, 20, 130, 42, "Settings", B_DARK, 0, true)) open_settings();
    if (tour) {
        int lv = blind_lv < NLEVELS ? blind_lv : NLEVELS - 1;
        textf(F_UIB, 17, 172, 38, LEFT, 0xffe9e2d2, "Blinds %s / %s", amt(H.sb), amt(H.bb));
        if (lv + 1 < NLEVELS) textf(F_UI, 15, 172, 58, LEFT, 0xffb9b2a0, LEVEL_HANDS > lvl_hands ? "Next level in %d hands" : "Next level after this hand", LEVEL_HANDS - lvl_hands + 1);
    } else {
        textf(F_UIB, 17, 172, 38, LEFT, 0xffe9e2d2, "No limit  %s / %s", amt(H.sb), amt(H.bb));
        textf(F_UI, 15, 172, 58, LEFT, 0xffb9b2a0, "Bankroll %s", money(me.bankroll));
        if (!over && !bust && H.s[HUMAN].stack < buyin && me.bankroll > 0 && !topup && (between || H.s[HUMAN].folded))
            if (button(600, 830, 160, 44, "Add chips", B_DARK, 0, true)) topup = true;
        if (topup) text(F_UI, 16, 680, 857, CENTER, 0xffd8cfb8, "Chips arrive next hand");
    }

    if (me.coach) draw_coach();
    if (over) {
        if (!result[0] || now < box_at) return;
        dim_all(0x90 / 255.0f);
        panel(520, 300, 560, 250, 1);
        text(F_SERIFB, 30, 800, 365, CENTER, 0xfff3d489, result);
        text(F_UIB, 22, 800, 415, CENTER, prize ? 0xff8fe0a8 : 0xffe9e2d2, result2);
        if (button(660, 460, 280, 56, "Back to the lobby", B_GOLD, K_ENTER, true)) go_lobby();
        return;
    }
    if (bust && now < box_at) return;
    if (bust) {
        dim_all(0x80 / 255.0f);
        panel(520, 320, 560, 220, 1);
        text(F_SERIFB, 28, 800, 378, CENTER, 0xfff3d489, "You are out of chips.");
        int64_t again = me.bankroll < buyin ? me.bankroll : buyin;
        again -= again % CHIP;
        char t[64];
        snprintf(t, sizeof t, "Buy in again, %s", money(again));
        if (button(545, 440, 270, 56, t, B_GOLD, 0, again >= H.bb * 20)) {
            me.bankroll -= again; H.s[HUMAN].stack = seat[HUMAN].stack = again; me.on_table = again;
            bust = false; next_hand = now + 0.5; app_save();
        }
        if (button(830, 440, 225, 56, "Leave", B_DARK, 0, true)) { poker_leave(); go_lobby(); }
        return;
    }
    if (my_turn()) { controls(); return; }
    if (H.playing && H.s[HUMAN].dealt && !H.s[HUMAN].folded && !H.s[HUMAN].allin && !H.tabled) {
        if (button(1340, 826, 240, 50, auto_fold ? "Will check or fold" : "Check or fold", auto_fold ? B_GOLD : B_DARK, 0, true)) auto_fold = !auto_fold;
    } else if ((H.playing || H.ev_head != H.ev_tail) && !skipping && (!H.s[HUMAN].dealt || H.s[HUMAN].folded)) {
        if (button(1340, 826, 240, 50, "Skip to next hand", B_DARK, K_SPACE, true)) { skipping = true; snd_muted = true; }
    } else if (between && H.hands) {
        if (button(1340, 826, 240, 50, "Next hand", B_GOLD, K_SPACE, true)) next_hand = now;
        if (!H.s[HUMAN].folded && H.s[HUMAN].dealt && !shown_mine && !H.s[HUMAN].shown)
            if (button(1130, 826, 200, 50, "Show my cards", B_DARK, 0, true)) {
                shown_mine = true; label(HUMAN, "Shows"); snd_play(S_FLIP, 0.8f, 800);
                next_hand += 1;
                for (int i = 1; i < SEATS; i++) if (H.s[i].dealt && preflop_pct(H.s[HUMAN].hole[0], H.s[HUMAN].hole[1]) > 0.5f) speak(i, SAY_LOSE, 0.3f);
            }
    }
}
