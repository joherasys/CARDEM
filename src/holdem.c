#include <string.h>
#include "holdem.h"

static HEvent *push(Holdem *h, HEventType t, int seat)
{
    HEvent *e = &h->ev[h->ev_tail < 127 ? h->ev_tail++ : 127];
    memset(e, 0, sizeof *e);
    e->type = t; e->seat = seat; e->card = NOCARD;
    return e;
}

bool he_event(Holdem *h, HEvent *out)
{
    if (h->ev_head == h->ev_tail) { h->ev_head = h->ev_tail = 0; return false; }
    *out = h->ev[h->ev_head++];
    return true;
}

void he_init(Holdem *h, int64_t sb, int64_t bb, bool tournament)
{
    memset(h, 0, sizeof *h);
    h->sb = sb; h->bb = bb; h->tournament = tournament;
    h->button = h->sb_seat = h->bb_seat = -1; h->to_act = -1;
    rng_seed_system(&h->rng);
}

static bool live(const HSeat *s) { return s->dealt && !s->folded; }
static bool ready(const HSeat *s) { return s->used && s->stack > 0; }

int he_live(const Holdem *h)
{
    int n = 0;
    for (int i = 0; i < SEATS; i++) n += live(&h->s[i]);
    return n;
}

int64_t he_pot(const Holdem *h)
{
    int64_t p = 0;
    for (int i = 0; i < SEATS; i++) if (h->s[i].dealt) p += h->s[i].total;
    return p;
}

static void put(Holdem *h, int seat, int64_t amt)
{
    HSeat *s = &h->s[seat];
    if (amt >= s->stack) { amt = s->stack; s->allin = true; }
    s->stack -= amt; s->bet += amt; s->total += amt;
}

static void award(Holdem *h);
static void end_street(Holdem *h);

static void advance(Holdem *h, int from)
{
    if (he_live(h) == 1) { end_street(h); return; }
    int movers = 0;
    int64_t others = 0;
    for (int i = 0; i < SEATS; i++) if (live(&h->s[i]) && !h->s[i].allin) movers++;
    for (int k = 1; k <= SEATS; k++) {
        int i = (from + k) % SEATS;
        HSeat *s = &h->s[i];
        if (!live(s) || s->allin || (s->acted && s->bet >= h->cur_bet)) continue;
        if (movers == 1) {            /* everyone else is all-in: is there anything to call? */
            for (int j = 0; j < SEATS; j++)
                if (j != i && h->s[j].dealt && h->s[j].bet > others) others = h->s[j].bet;
            if (s->bet >= others) continue;
        }
        h->to_act = i;
        return;
    }
    end_street(h);
}

static bool deal_order(Holdem *h, int k, int *seat)
{
    *seat = (h->button + 1 + k) % SEATS;
    return h->s[*seat].dealt;
}

static bool move_blinds(Holdem *h)
{
    int n = 0;
    for (int i = 0; i < SEATS; i++) if (ready(&h->s[i])) n++;
    if (n < 2) return false;
    if (h->bb_seat < 0) {
        do h->button = rng_int(&h->rng, SEATS); while (!ready(&h->s[h->button]));
        int i = h->button;
        if (n > 2) do i = (i + 1) % SEATS; while (!ready(&h->s[i]));
        h->sb_seat = i;
        do i = (i + 1) % SEATS; while (!ready(&h->s[i]));
        h->bb_seat = i;
        for (int j = 0; j < SEATS; j++) h->s[j].waiting = false;
        return true;
    }
    /* Dead button: the big blind always moves to the next player, and the
       small blind and button follow it even onto an empty seat. */
    int bb = h->bb_seat;
    do bb = (bb + 1) % SEATS; while (!ready(&h->s[bb]));
    h->s[bb].waiting = false;
    int active = 0, other = -1;
    for (int i = 0; i < SEATS; i++) if (ready(&h->s[i]) && !h->s[i].waiting) {
        active++;
        if (i != bb) other = i;
    }
    if (active < 2) {                 /* only newcomers are left: let them all in */
        for (int i = 0; i < SEATS; i++) h->s[i].waiting = false;
        h->bb_seat = -1;
        return move_blinds(h);
    }
    if (active == 2) h->button = h->sb_seat = other;
    else { h->button = h->sb_seat; h->sb_seat = h->bb_seat; }
    h->bb_seat = bb;
    return true;
}

bool he_start(Holdem *h)
{
    if (h->playing || !move_blinds(h)) return false;
    h->ev_head = h->ev_tail = 0;
    for (int i = 0; i < SEATS; i++) {
        HSeat *s = &h->s[i];
        s->dealt = ready(s) && !s->waiting;
        s->folded = s->allin = s->acted = s->shown = s->vpip_now = s->pfr_now = false;
        s->bet = s->total = s->acted_to = 0;
        s->pf = s->bets_post = s->calls_post = 0;
        s->hole[0] = s->hole[1] = NOCARD;
        if (s->dealt) s->n_hands++;
    }
    for (int i = 0; i < 52; i++) h->deck[i] = (Card)i;
    shuffle(&h->rng, h->deck, 52);
    h->top = h->nboard = h->raises = 0;
    h->aggressor = -1; h->tabled = false; h->playing = true; h->hands++;

    if (h->s[h->sb_seat].dealt) {
        put(h, h->sb_seat, h->sb);
        HEvent *e = push(h, HE_BLIND, h->sb_seat);
        e->amt = e->to = h->s[h->sb_seat].bet; e->allin = h->s[h->sb_seat].allin;
    }
    put(h, h->bb_seat, h->bb);
    HEvent *e = push(h, HE_BLIND, h->bb_seat);
    e->a = 1; e->amt = e->to = h->s[h->bb_seat].bet; e->allin = h->s[h->bb_seat].allin;

    for (int r = 0; r < 2; r++) for (int k = 0; k < SEATS; k++) {
        int i;
        if (!deal_order(h, k, &i)) continue;
        h->s[i].hole[r] = h->deck[h->top++];
        e = push(h, HE_HOLE, i);
        e->a = r; e->card = h->s[i].hole[r];
    }
    h->cur_bet = h->last_raise = h->bb;
    advance(h, h->bb_seat);
    return true;
}

Legal he_legal(const Holdem *h)
{
    Legal l = {0};
    if (!h->playing || h->to_act < 0) return l;
    const HSeat *s = &h->s[h->to_act];
    int64_t need = h->cur_bet - s->bet;
    l.to_call = need < s->stack ? need : s->stack;
    l.max_to = s->bet + s->stack;
    l.min_to = h->cur_bet + h->last_raise;
    if (l.min_to > l.max_to) l.min_to = l.max_to;
    bool rival = false;
    for (int i = 0; i < SEATS; i++)
        if (i != h->to_act && live(&h->s[i]) && !h->s[i].allin) rival = true;
    /* A short all-in does not reopen the betting for someone who already acted. */
    bool open = !s->acted || h->cur_bet - s->acted_to >= h->last_raise;
    l.can_raise = rival && open && s->stack > need;
    return l;
}

void he_act(Holdem *h, Action a)
{
    if (!h->playing || h->to_act < 0) return;
    Legal l = he_legal(h);
    int seat = h->to_act;
    HSeat *s = &h->s[seat];
    bool pre = h->nboard == 0;

    if (a.type >= ACT_BET && !l.can_raise) a.type = ACT_CALL;
    if (a.type <= ACT_CHECK && l.to_call == 0) a.type = ACT_CHECK;
    if (a.type == ACT_CHECK && l.to_call > 0) a.type = ACT_FOLD;
    if (a.type == ACT_CALL && l.to_call == 0) a.type = ACT_CHECK;

    HEvent *e = push(h, HE_ACT, seat);
    if (a.type == ACT_FOLD) {
        s->folded = true;
        s->n_folds++;
    } else if (a.type == ACT_CALL) {
        e->amt = l.to_call;
        put(h, seat, l.to_call);
        s->n_calls++;
        if (pre) { if (s->pf < 1) s->pf = 1; s->vpip_now = true; } else s->calls_post++;
    } else if (a.type >= ACT_BET) {
        int64_t to = a.to;
        if (to > l.max_to) to = l.max_to;
        if (to < l.min_to) to = l.min_to;
        if (to != l.max_to) to -= to % CHIP;
        if (to < l.min_to) to = l.min_to;
        a.type = h->cur_bet > 0 ? ACT_RAISE : ACT_BET;
        e->amt = to - s->bet;
        put(h, seat, to - s->bet);
        if (to - h->cur_bet >= h->last_raise) h->last_raise = to - h->cur_bet;
        h->cur_bet = to;
        h->aggressor = seat;
        h->raises++;
        s->n_bets++;
        if (pre) { s->pf = h->raises > 1 ? 3 : 2; s->vpip_now = s->pfr_now = true; }
        else s->bets_post++;
    }
    s->acted = true; s->acted_to = h->cur_bet;
    e->a = a.type; e->to = s->bet; e->allin = s->allin && a.type != ACT_FOLD;
    h->to_act = -1;
    advance(h, seat);
}

static void end_street(Holdem *h)
{
    int64_t a = 0, b = 0;             /* two largest bets */
    int who = -1;
    h->to_act = -1;
    for (int i = 0; i < SEATS; i++) if (h->s[i].dealt) {
        int64_t v = h->s[i].bet;
        if (v > a) { b = a; a = v; who = i; } else if (v > b) b = v;
    }
    if (who >= 0 && a > b && live(&h->s[who])) {
        HSeat *s = &h->s[who];
        s->bet -= a - b; s->total -= a - b; s->stack += a - b; s->allin = false;
        push(h, HE_REFUND, who)->amt = a - b;
    }
    if (a > 0) push(h, HE_GATHER, -1)->amt = he_pot(h);
    for (int i = 0; i < SEATS; i++) { h->s[i].bet = h->s[i].acted_to = 0; h->s[i].acted = false; }
    h->cur_bet = 0; h->last_raise = h->bb; h->raises = 0;

    if (he_live(h) == 1 || h->nboard == 5) { award(h); return; }
    int movers = 0;
    for (int i = 0; i < SEATS; i++) if (live(&h->s[i]) && !h->s[i].allin) movers++;
    if (movers <= 1 && !h->tabled) {
        h->tabled = true;
        for (int k = 0; k < SEATS; k++) {
            int i;
            if (deal_order(h, k, &i) && live(&h->s[i])) { h->s[i].shown = true; push(h, HE_SHOW, i); }
        }
    }
    h->aggressor = -1;
    h->top++;
    push(h, HE_BURN, -1);
    for (int n = h->nboard == 0 ? 3 : 1; n > 0; n--) {
        HEvent *e = push(h, HE_BOARD, -1);
        e->a = h->nboard;
        e->card = h->board[h->nboard++] = h->deck[h->top++];
    }
    if (movers <= 1) end_street(h); else advance(h, h->button);
}

int he_pots(const Holdem *h, Pot out[SEATS])
{
    int64_t t[SEATS];
    int n = 0;
    for (int i = 0; i < SEATS; i++) t[i] = h->s[i].dealt ? h->s[i].total : 0;
    for (;;) {
        int64_t lvl = 0;
        Pot p = {0};
        for (int i = 0; i < SEATS; i++)
            if (live(&h->s[i]) && t[i] > 0 && (!lvl || t[i] < lvl)) lvl = t[i];
        if (!lvl) break;
        for (int i = 0; i < SEATS; i++) {
            if (live(&h->s[i]) && t[i] > 0) p.who |= 1u << i;
            int64_t x = t[i] < lvl ? t[i] : lvl;
            p.amt += x; t[i] -= x;
        }
        if (n && out[n - 1].who == p.who) out[n - 1].amt += p.amt; else out[n++] = p;
    }
    for (int i = 0; i < SEATS && n; i++) out[n - 1].amt += t[i];
    return n;
}

static void award(Holdem *h)
{
    Pot pot[SEATS];
    uint32_t score[SEATS] = {0};
    unsigned win[SEATS] = {0}, winners = 0;
    int n = he_pots(h, pot);
    bool contested = he_live(h) > 1;

    if (contested) for (int i = 0; i < SEATS; i++) if (live(&h->s[i])) {
        Card c[7] = {h->s[i].hole[0], h->s[i].hole[1]};
        memcpy(c + 2, h->board, 5);
        score[i] = eval_cards(c, 7);
    }
    for (int p = 0; p < n; p++) {
        uint32_t best = 0;
        for (int i = 0; i < SEATS; i++) if (pot[p].who >> i & 1 && score[i] > best) best = score[i];
        for (int i = 0; i < SEATS; i++) if (pot[p].who >> i & 1 && score[i] == best) win[p] |= 1u << i;
        winners |= win[p];
    }
    if (contested && !h->tabled) {    /* last aggressor shows first, beaten hands may be mucked */
        uint32_t best = 0;
        int first = h->aggressor >= 0 ? h->aggressor : (h->button + 1) % SEATS;
        for (int k = 0; k < SEATS; k++) {
            int i = (first + k) % SEATS;
            if (!live(&h->s[i])) continue;
            if (score[i] >= best || winners >> i & 1) {
                if (score[i] > best) best = score[i];
                h->s[i].shown = true;
                push(h, HE_SHOW, i);
            } else push(h, HE_MUCK, i);
        }
    }
    if (!h->tournament && h->nboard >= 3 && n) {      /* no flop, no drop */
        int64_t rake = he_pot(h) / 20, cap = h->bb * 2;
        if (rake > cap) rake = cap;
        rake -= rake % CHIP;
        if (rake > 0 && rake < pot[0].amt) {
            pot[0].amt -= rake;
            push(h, HE_RAKE, -1)->amt = rake;
        }
    }
    for (int p = n - 1; p >= 0; p--) {
        int cnt = __builtin_popcount(win[p]);
        if (!cnt) continue;
        int64_t share = pot[p].amt / cnt;
        share -= share % CHIP;
        int64_t odd = pot[p].amt - share * cnt;
        for (int k = 0; k < SEATS; k++) {             /* odd chips go left of the button */
            int i = (h->button + 1 + k) % SEATS;
            if (!(win[p] >> i & 1)) continue;
            int64_t extra = odd < CHIP ? odd : CHIP;
            odd -= extra;
            h->s[i].stack += share + extra;
            HEvent *e = push(h, HE_WIN, i);
            e->a = p; e->amt = share + extra; e->score = score[i]; e->to = n;
        }
    }
    for (int i = 0; i < SEATS; i++) {
        h->s[i].n_vpip += h->s[i].vpip_now;
        h->s[i].n_pfr += h->s[i].pfr_now;
    }
    h->playing = false;
    push(h, HE_END, -1);
}
