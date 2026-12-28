#include <string.h>
#include <math.h>
#include "bot.h"

static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

void bot_view(const Holdem *h, int seat, BotView *v)
{
    memset(v, 0, sizeof *v);
    const HSeat *me = &h->s[seat];
    v->hole[0] = me->hole[0]; v->hole[1] = me->hole[1];
    memcpy(v->board, h->board, 5);
    v->nboard = h->nboard; v->me = seat; v->raises = h->raises;
    v->pot = he_pot(h); v->stack = me->stack; v->my_bet = me->bet;
    v->bb = h->bb; v->cur_bet = h->cur_bet; v->tournament = h->tournament;
    if (h->to_act == seat) v->legal = he_legal(h);
    v->was_raiser = me->pf >= 2;
    v->in_bb = seat == h->bb_seat;
    for (int i = 0; i < SEATS; i++) {
        const HSeat *s = &h->s[i];
        if (!s->dealt) continue;
        v->dealt++;
        if (s->folded) continue;
        v->nlive++;
        if (i == seat) continue;
        BotOpp *o = &v->opp[i];
        o->live = true; o->allin = s->allin; o->stack = s->stack; o->bet = s->bet;
        o->pf = s->pf; o->bets_post = s->bets_post; o->calls_post = s->calls_post;
        o->hands = s->n_hands;
        o->vpip = s->n_hands ? (float)s->n_vpip / (float)s->n_hands : 0.3f;
        o->pfr = s->n_hands ? (float)s->n_pfr / (float)s->n_hands : 0.15f;
        if (h->nboard == 0 && s->pf == 1) v->limpers++;
        if (!s->allin && !s->acted) v->behind++;
    }
    int last = -1;                    /* who closes the action after the flop */
    for (int k = 1; k <= SEATS; k++) {
        int i = (h->button + k) % SEATS;
        if (h->s[i].dealt && !h->s[i].folded && !h->s[i].allin) last = i;
    }
    v->last_to_act = last == seat;
}

static float range_width(const BotOpp *o)
{
    float known = clampf((float)o->hands / 30.0f, 0, 1);
    switch (o->pf) {
    case 1: return clampf(0.42f + (o->vpip * 1.25f - 0.42f) * known, 0.12f, 0.95f);
    case 2: return clampf(0.24f + (o->pfr * 1.25f - 0.24f) * known, 0.06f, 0.7f);
    case 3: return 0.08f;
    default: return 1.0f;
    }
}

static int suit_max(const Card *h, const Card *b, int nb)
{
    int n[4] = {0}, best = 0;
    for (int i = 0; i < nb; i++) n[SUIT(b[i])]++;
    n[SUIT(h[0])]++; n[SUIT(h[1])]++;
    for (int s = 0; s < 4; s++) {
        bool mine = SUIT(h[0]) == s || SUIT(h[1]) == s;
        if (mine && n[s] > best) best = n[s];
    }
    return best;
}

float bot_equity(const BotView *v, float realism, int trials, Rng *rng)
{
    Card deck[52];
    int nd = 0, idx[SEATS], n = 0;
    uint64_t known = 1ull << v->hole[0] | 1ull << v->hole[1];
    for (int i = 0; i < v->nboard; i++) known |= 1ull << v->board[i];
    for (int i = 0; i < 52; i++) if (!(known >> i & 1)) deck[nd++] = (Card)i;
    float width[SEATS], firm[SEATS];
    for (int i = 0; i < SEATS; i++) if (v->opp[i].live) {
        const BotOpp *o = &v->opp[i];
        width[n] = range_width(o);
        firm[n] = 1.0f - powf(0.42f, (float)o->bets_post) * powf(0.62f, (float)o->calls_post);
        idx[n++] = i;
    }
    if (!n) return 1.0f;
    int board_cat = v->nboard >= 3 ? 0 : -1;
    if (v->nboard >= 5) board_cat = CATEGORY(eval_cards(v->board, 5));
    else if (v->nboard >= 3) {
        for (int i = 0; i < v->nboard; i++) for (int j = 0; j < i; j++)
            if (RANK(v->board[i]) == RANK(v->board[j]) && board_cat < 1) board_cat = 1;
    }
    double won = 0;
    for (int t = 0; t < trials; t++) {
        Card theirs[SEATS][2], board[7];
        int left = nd;
        for (int k = 0; k < n; k++) {
            int a = 0, b = 0;
            for (int tries = 0; tries < 14; tries++) {
                a = rng_int(rng, left);
                do b = rng_int(rng, left); while (b == a);
                if (rng_f(rng) >= realism) break;
                Card hh[2] = {deck[a], deck[b]};
                if (preflop_pct(hh[0], hh[1]) > width[k]) continue;
                if (v->nboard >= 3 && firm[k] > 0) {
                    Card c[7] = {hh[0], hh[1]};
                    memcpy(c + 2, v->board, (size_t)v->nboard);
                    int cat = CATEGORY(eval_cards(c, v->nboard + 2));
                    bool ok = cat > board_cat
                        || (v->nboard < 5 && suit_max(hh, v->board, v->nboard) >= 4);
                    if (!ok && rng_f(rng) < firm[k]) continue;
                    if (cat == board_cat + 1 && cat < TRIPS && firm[k] > 0.75f && rng_f(rng) < 0.4f) continue;
                }
                break;
            }
            theirs[k][0] = deck[a]; theirs[k][1] = deck[b];
            if (a < b) { int x = a; a = b; b = x; }
            Card x = deck[--left]; deck[left] = deck[a]; deck[a] = x;
            x = deck[--left]; deck[left] = deck[b]; deck[b] = x;
        }
        memcpy(board, v->board, (size_t)v->nboard);
        for (int i = v->nboard; i < 5; i++) {
            int a = rng_int(rng, left);
            Card x = deck[--left]; board[i] = deck[left] = deck[a]; deck[a] = x;
        }
        board[5] = v->hole[0]; board[6] = v->hole[1];
        uint32_t me = eval_cards(board, 7);
        int ties = 1;
        for (int k = 0; k < n && ties; k++) {
            board[5] = theirs[k][0]; board[6] = theirs[k][1];
            uint32_t s = eval_cards(board, 7);
            if (s > me) ties = 0; else if (s == me) ties++;
        }
        if (ties) won += 1.0 / ties;
    }
    (void)idx;
    return (float)(won / trials);
}

static bool has_draw(const BotView *v)
{
    if (v->nboard < 3 || v->nboard > 4) return false;
    if (suit_max(v->hole, v->board, v->nboard) == 4) return true;
    unsigned all = 1u << RANK(v->hole[0]) | 1u << RANK(v->hole[1]), b = 0;
    for (int i = 0; i < v->nboard; i++) b |= 1u << RANK(v->board[i]);
    all |= b;
    for (int lo = 1; lo + 3 < 12; lo++) {             /* open-ended, using a hole card */
        unsigned run = 15u << lo;
        if ((all & run) == run && (b & run) != run) return true;
    }
    return false;
}

static int64_t tidy(const BotView *v, float amount)   /* people bet round numbers */
{
    int64_t unit = v->bb >= 4 * CHIP ? v->bb / 2 : CHIP;
    if (amount > (float)v->bb * 30) unit = v->bb * 5;
    else if (amount > (float)v->bb * 10) unit = v->bb;
    unit -= unit % CHIP;
    if (unit < CHIP) unit = CHIP;
    return ((int64_t)amount + unit / 2) / unit * unit;
}

static Action raise_to(const BotView *v, float to)
{
    int64_t t = tidy(v, to);
    if (t < v->legal.min_to) t = v->legal.min_to;
    if ((float)(t - v->my_bet) > (float)v->stack * 0.62f) t = v->legal.max_to;
    if (t > v->legal.max_to) t = v->legal.max_to;
    return (Action){v->cur_bet ? ACT_RAISE : ACT_BET, t};
}

static const Action FOLD = {ACT_FOLD, 0}, CALL = {ACT_CALL, 0}, CHECK = {ACT_CHECK, 0};

static Decision preflop(const BotView *v, const Style *st, float tilt, Rng *rng)
{
    Decision d = {.act = v->legal.to_call ? FOLD : CHECK};
    float pct = preflop_pct(v->hole[0], v->hole[1]);
    pct = clampf(pct + (rng_f(rng) - 0.5f) * 0.10f * (1 - st->skill), 0, 1);
    float loose = st->loose * (1 + tilt * 0.8f), aggr = clampf(st->aggr + tilt * 0.3f, 0, 1);
    float scale = loose / 0.25f;
    float bb = (float)v->bb, call = (float)v->legal.to_call;
    float eff = 0;                    /* deepest stack that can still oppose us */
    for (int i = 0; i < SEATS; i++) if (v->opp[i].live) {
        float s = (float)(v->opp[i].stack + v->opp[i].bet);
        if (s > eff) eff = s;
    }
    float mine = (float)(v->stack + v->my_bet);
    if (mine < eff) eff = mine;
    float deep = eff / bb;

    static const float open_by_behind[6] = {0.40f, 0.42f, 0.44f, 0.27f, 0.21f, 0.17f};
    int behind = v->behind > 5 ? 5 : v->behind;
    float open = open_by_behind[behind];
    if (v->dealt <= 3) open += 0.12f;
    if (v->dealt == 2) open += 0.25f;
    if (!v->tournament || st->skill > 0.6f) open *= 1.0f;
    open = clampf(open * (0.45f + 0.55f * scale), 0.06f, 0.92f);

    /* Short stack: all-in or fold. */
    if (deep <= 11 && v->legal.can_raise && v->raises == 0) {
        float jam = clampf(open * (0.7f + 3.5f / (deep + 1)), 0.08f, 0.85f);
        if (pct < jam) { d.act = (Action){ACT_RAISE, v->legal.max_to}; d.think = 0.6f; }
        else if (loose > 0.4f && pct < jam + 0.2f && deep > 5) d.act = v->legal.to_call ? CALL : CHECK;
        return d;
    }
    /* A call for a big part of the stack is an all-in decision. */
    if (v->legal.to_call && call > (float)v->stack * 0.33f) {
        float eq = bot_equity(v, 0.35f + 0.6f * st->skill, 900, rng);
        float need = call / ((float)v->pot + call);
        eq += st->sticky * 0.05f + tilt * 0.05f;
        if (v->tournament) need += 0.02f + 0.03f * st->skill;
        d.think = 1.2f;
        if (eq > need + 0.02f) {
            d.act = CALL;
            if (v->legal.can_raise && eq > 0.56f) d.act = (Action){ACT_RAISE, v->legal.max_to};
        }
        return d;
    }
    if (v->raises == 0) {
        if (pct < open) {
            bool pump = v->legal.can_raise && (rng_f(rng) < aggr * 1.15f || pct < 0.05f);
            if (pump) {
                float size = 2.3f + (1 - st->skill) * rng_f(rng) * 2.0f + (float)v->limpers;
                if (!v->tournament) size += 0.4f;
                d.act = raise_to(v, size * bb);
            } else d.act = v->legal.to_call ? CALL : CHECK;
        } else if (v->legal.to_call && pct < open * 1.35f + (loose - 0.25f) && loose > 0.3f) d.act = CALL;
        else if (v->legal.to_call && call <= bb * 0.5f && pct < 0.65f && v->limpers) d.act = CALL;
        return d;
    }
    float odds = call / ((float)v->pot + call);
    float size_pen = clampf(1.25f - call / bb * 0.07f, 0.25f, 1.1f);
    if (v->raises == 1) {
        float three = 0.028f + 0.045f * aggr;
        float defend = 0.17f * (0.4f + 0.6f * scale) * size_pen * (v->in_bb ? 1.9f : v->last_to_act ? 1.25f : 1.0f);
        if (v->dealt <= 3) defend *= 1.5f;
        defend = clampf(defend + st->sticky * 0.10f, 0.05f, 0.8f);
        bool light = pct < defend * 1.6f && pct > defend && rng_f(rng) < st->bluff * 0.16f;
        if (v->legal.can_raise && (pct < three || light)) {
            d.act = raise_to(v, (float)v->cur_bet * (v->last_to_act ? 3.0f : 3.7f) + (float)v->limpers * bb);
            d.bluffing = light;
            d.think = 0.8f;
        } else if (pct < defend) { d.act = CALL; d.think = 0.4f; }
        return d;
    }
    d.think = 1.3f;                   /* re-raised pot */
    if (pct < 0.014f + 0.012f * aggr && v->legal.can_raise) d.act = raise_to(v, (float)v->cur_bet * 2.4f);
    else if (pct < (0.05f + st->sticky * 0.05f) * (0.5f + 0.5f * scale) * (odds < 0.3f ? 1.5f : 1.0f)) d.act = CALL;
    return d;
}

static Decision postflop(const BotView *v, const Style *st, float tilt, Rng *rng)
{
    Decision d = {.act = v->legal.to_call ? FOLD : CHECK};
    int n = v->nlive - 1;
    float e = bot_equity(v, st->skill, 700, rng);
    e += (rng_f(rng) + rng_f(rng) - 1) * 0.12f * (1 - st->skill);
    e = clampf(e + tilt * 0.06f, 0, 1);
    float aggr = clampf(st->aggr + tilt * 0.3f, 0, 1), bluff = clampf(st->bluff + tilt * 0.25f, 0, 1);
    float pot = (float)v->pot, call = (float)v->legal.to_call;
    bool draw = has_draw(v);
    int suits[4] = {0}, wet = 0;
    for (int i = 0; i < v->nboard; i++) if (++suits[SUIT(v->board[i])] >= 2) wet = 1;
    float fair = 1.0f / (float)(n + 1), edge = (e - fair) / (1 - fair);

    /* Players who call too much should not be bluffed. */
    float callers = 0;
    for (int i = 0; i < SEATS; i++) if (v->opp[i].live && v->opp[i].hands > 12) callers += v->opp[i].vpip;
    float respect = clampf(1.35f - st->skill * callers / (float)n * 1.5f, 0.35f, 1.35f);

    if (v->legal.to_call == 0) {
        float p, want = 0.30f - 0.10f * aggr;
        if (!v->legal.can_raise) return d;
        if (edge > want) {
            p = 0.45f + 0.55f * aggr;
            if (edge > 0.85f && v->nboard == 3 && !wet) p *= 0.7f;      /* slow-play */
            if (rng_f(rng) < p) {
                float frac = wet && v->nboard < 5 ? 0.62f : 0.45f;
                frac += (edge - want) * 0.35f + (rng_f(rng) - 0.5f) * 0.2f;
                d.act = raise_to(v, pot * frac);
            }
            d.think = 0.4f;
        } else {
            p = bluff * (v->was_raiser && v->nboard == 3 ? 1.5f : 0.45f) * (v->last_to_act ? 1.35f : 0.8f);
            if (draw) p += aggr * 0.35f;
            p *= powf(0.5f, (float)(n - 1)) * respect;
            if (rng_f(rng) < p) {
                float frac = v->nboard == 5 ? 0.7f : 0.45f + rng_f(rng) * 0.2f;
                d.act = raise_to(v, pot * frac);
                d.bluffing = true;
                d.think = 0.7f;
            }
        }
        return d;
    }
    float need = call / (pot + call);
    bool big = call > (float)v->stack * 0.4f;
    float raise_at = 0.70f + 0.07f * (float)v->raises - 0.05f * aggr;
    if (n > 1) raise_at -= 0.06f * (float)(n - 1);
    float gap = e - need;
    d.think = 0.4f + 1.8f * clampf(1 - fabsf(gap) * 5, 0, 1) + (big ? 0.8f : 0);
    if (v->legal.can_raise && e > raise_at && rng_f(rng) < 0.25f + 0.7f * aggr) {
        float mult = 2.5f + rng_f(rng) * 0.8f;
        float to = (float)v->cur_bet * mult;
        if (to < (float)v->cur_bet + pot * 0.5f) to = (float)v->cur_bet + pot * 0.5f;
        d.act = raise_to(v, to);
        return d;
    }
    if (v->legal.can_raise && v->raises == 1 && !big && v->nboard < 5
        && rng_f(rng) < bluff * (draw ? 0.35f : 0.05f) * respect) {
        d.act = raise_to(v, (float)v->cur_bet * 2.8f);
        d.bluffing = true;
        return d;
    }
    float margin = 0.035f - 0.17f * st->sticky * (big ? 0.5f : 1.0f);
    if (draw && !big) margin -= 0.05f + 0.03f * st->skill;
    if (v->tournament && big) margin += 0.03f;
    if (gap > margin) d.act = CALL;
    else if (gap > margin - 0.06f && !big && rng_f(rng) < 0.3f) d.act = CALL;
    return d;
}

Decision bot_decide(const BotView *v, const Style *st, float tilt, Rng *rng)
{
    Decision d = v->nboard ? postflop(v, st, tilt, rng) : preflop(v, st, tilt, rng);
    if (d.act.type == ACT_FOLD && !v->legal.to_call) d.act = CHECK;
    /* Easy decisions are quick, close ones take time, and everybody varies. */
    float r = rng_f(rng);
    d.think = 0.65f + d.think + r * r * 1.6f;
    if (d.act.type == ACT_FOLD && !v->nboard) d.think *= 0.7f;
    return d;
}
