#include <string.h>
#include "blackjack.h"

static BEvent *push(Blackjack *b, BEventType t, int seat, int hand)
{
    BEvent *e = &b->ev[b->ev_tail < 255 ? b->ev_tail++ : 255];
    memset(e, 0, sizeof *e);
    e->type = t; e->seat = seat; e->hand = hand; e->card = NOCARD;
    return e;
}

bool bj_event(Blackjack *b, BEvent *out)
{
    if (b->ev_head == b->ev_tail) { b->ev_head = b->ev_tail = 0; return false; }
    *out = b->ev[b->ev_head++];
    return true;
}

static int value(Card c) { int r = RANK(c); return r == 12 ? 11 : r >= 8 ? 10 : r + 2; }

int bj_total(const Card *c, int n, bool *soft)
{
    int t = 0, aces = 0;
    for (int i = 0; i < n; i++) { t += value(c[i]); aces += value(c[i]) == 11; }
    while (t > 21 && aces) { t -= 10; aces--; }
    if (soft) *soft = aces > 0;
    return t;
}

static bool natural(const BjHand *h) { return h->n == 2 && !h->split && bj_total(h->c, 2, NULL) == 21; }

void bj_init(Blackjack *b)
{
    memset(b, 0, sizeof *b);
    rng_seed_system(&b->rng);
    b->need_shuffle = true;
}

static Card draw(Blackjack *b)
{
    if (b->pos >= SHOE) {             /* cannot happen with the cut card, but never read past the end */
        shuffle(&b->rng, b->shoe, SHOE);
        b->pos = 0;
    }
    Card c = b->shoe[b->pos++];
    if (b->pos >= b->cut && !b->need_shuffle) {
        b->need_shuffle = true;
        push(b, BE_CUTCARD, -1, 0);
    }
    return c;
}

static void to_hand(Blackjack *b, int seat, int hand)
{
    BjHand *h = &b->s[seat].h[hand];
    Card c = draw(b);
    BEvent *e = push(b, BE_CARD, seat, hand);
    e->a = h->n; e->card = c;
    h->c[h->n++] = c;
}

static void to_dealer(Blackjack *b)
{
    Card c = draw(b);
    BEvent *e = push(b, BE_CARD, -1, 0);
    e->a = b->nd; e->card = c;
    b->d[b->nd++] = c;
}

static void settle(Blackjack *b, int seat, int hand, BjResult r)
{
    BjHand *h = &b->s[seat].h[hand];
    if (h->result) return;
    int64_t back = 0;
    switch (r) {
    case BR_PUSH: back = h->bet; break;
    case BR_WIN: back = h->bet * 2; break;
    case BR_BLACKJACK: back = h->bet + h->bet * 3 / 2; break;
    case BR_SURRENDER: back = h->bet / 2; break;
    default: break;
    }
    h->result = r; h->done = true;
    b->s[seat].bank += back;
    BEvent *e = push(b, BE_RESULT, seat, hand);
    e->a = r; e->amt = back;
}

static void finish(Blackjack *b)
{
    b->phase = BP_BET;
    push(b, BE_END, -1, 0);
}

static void dealer_plays(Blackjack *b)
{
    bool wanted = false;
    for (int i = 0; i < BJ_SEATS; i++) for (int j = 0; j < b->s[i].nh; j++)
        if (!b->s[i].h[j].result) wanted = true;
    push(b, BE_REVEAL, -1, 0)->card = b->d[1];
    if (wanted) while (bj_total(b->d, b->nd, NULL) < 17) to_dealer(b);
    int dt = bj_total(b->d, b->nd, NULL);
    for (int i = 0; i < BJ_SEATS; i++) for (int j = 0; j < b->s[i].nh; j++) {
        BjHand *h = &b->s[i].h[j];
        int t = bj_total(h->c, h->n, NULL);
        settle(b, i, j, dt > 21 || t > dt ? BR_WIN : t == dt ? BR_PUSH : BR_LOSE);
    }
    finish(b);
}

static void next_hand(Blackjack *b)   /* move on to the next hand that needs a decision */
{
    for (; b->seat < BJ_SEATS; b->seat++, b->hand = 0) {
        BjSeat *s = &b->s[b->seat];
        for (; b->hand < s->nh; b->hand++) {
            BjHand *h = &s->h[b->hand];
            if (h->done) continue;
            if (natural(h)) { settle(b, b->seat, b->hand, BR_BLACKJACK); continue; }
            if (h->n == 1) {          /* second card of a split hand */
                to_hand(b, b->seat, b->hand);
                if (RANK(h->c[0]) == 12) h->done = true;
            }
            if (bj_total(h->c, h->n, NULL) == 21) h->done = true;
            if (!h->done) return;
        }
    }
    dealer_plays(b);
}

static void after_insurance(Blackjack *b)
{
    bool bj = bj_total(b->d, 2, NULL) == 21;
    if (value(b->d[0]) >= 10) push(b, BE_PEEK, -1, 0)->a = bj;
    for (int i = 0; i < BJ_SEATS; i++) if (b->s[i].insurance) {
        BEvent *e = push(b, BE_INSURE_RESULT, i, 0);
        e->a = bj;
        e->amt = bj ? b->s[i].insurance * 3 : 0;
        b->s[i].bank += e->amt;
    }
    if (bj) {
        push(b, BE_REVEAL, -1, 0)->card = b->d[1];
        for (int i = 0; i < BJ_SEATS; i++) if (b->s[i].nh)
            settle(b, i, 0, natural(&b->s[i].h[0]) ? BR_PUSH : BR_LOSE);
        finish(b);
        return;
    }
    b->phase = BP_PLAY; b->seat = b->hand = 0;
    next_hand(b);
}

bool bj_deal(Blackjack *b)
{
    if (b->phase != BP_BET) return false;
    bool any = false;
    for (int i = 0; i < BJ_SEATS; i++) {
        BjSeat *s = &b->s[i];
        memset(s->h, 0, sizeof s->h);
        s->nh = 0; s->insurance = 0; s->asked = false;
        if (s->bet > s->bank) s->bet = 0;
        if (s->bet <= 0) continue;
        s->bank -= s->bet;
        s->h[0].bet = s->bet; s->nh = 1;
        any = true;
    }
    if (!any) return false;
    b->nd = 0;
    b->ev_head = b->ev_tail = 0;
    if (b->need_shuffle) {
        for (int i = 0; i < SHOE; i++) b->shoe[i] = (Card)(i % 52);
        shuffle(&b->rng, b->shoe, SHOE);
        b->cut = SHOE - 65 - rng_int(&b->rng, 26);    /* about a deck and a half stays behind */
        b->pos = 0;
        b->need_shuffle = false;
        push(b, BE_SHUFFLE, -1, 0);
        push(b, BE_BURN, -1, 0);
        b->pos++;
    }
    for (int r = 0; r < 2; r++) {
        for (int i = 0; i < BJ_SEATS; i++) if (b->s[i].nh) to_hand(b, i, 0);
        to_dealer(b);
    }
    b->ev[b->ev_tail - 1].a = 1;
    if (value(b->d[0]) == 11) {
        b->phase = BP_INSURANCE;
        push(b, BE_INSURE, -1, 0);
    } else after_insurance(b);
    return true;
}

void bj_insure(Blackjack *b, int seat, bool yes)
{
    BjSeat *s = &b->s[seat];
    if (b->phase != BP_INSURANCE || !s->nh || s->asked) return;
    s->asked = true;
    int64_t amt = s->bet / 2;
    if (yes && amt <= s->bank) { s->bank -= amt; s->insurance = amt; }
    for (int i = 0; i < BJ_SEATS; i++) if (b->s[i].nh && !b->s[i].asked) return;
    after_insurance(b);
}

bool bj_can(const Blackjack *b, BjMove m)
{
    if (b->phase != BP_PLAY) return false;
    const BjSeat *s = &b->s[b->seat];
    const BjHand *h = &s->h[b->hand];
    switch (m) {
    case BJ_DOUBLE: return h->n == 2 && s->bank >= h->bet;
    case BJ_SPLIT: return h->n == 2 && value(h->c[0]) == value(h->c[1]) && s->nh < BJ_HANDS && s->bank >= h->bet;
    case BJ_SURRENDER: return h->n == 2 && !h->split;
    default: return true;
    }
}

void bj_move(Blackjack *b, BjMove m)
{
    if (!bj_can(b, m)) return;
    BjSeat *s = &b->s[b->seat];
    BjHand *h = &s->h[b->hand];
    BEvent *e = push(b, m == BJ_SPLIT ? BE_SPLIT : BE_MOVE, b->seat, b->hand);
    e->a = m;
    switch (m) {
    case BJ_STAND: h->done = true; break;
    case BJ_SURRENDER: settle(b, b->seat, b->hand, BR_SURRENDER); break;
    case BJ_DOUBLE:
        e->amt = h->bet;
        s->bank -= h->bet; h->bet *= 2; h->doubled = true; h->done = true;
        /* fall through */
    case BJ_HIT:
        to_hand(b, b->seat, b->hand);
        if (bj_total(h->c, h->n, NULL) > 21) settle(b, b->seat, b->hand, BR_BUST);
        break;
    case BJ_SPLIT:
        e->amt = h->bet;
        s->bank -= h->bet;
        memmove(h + 2, h + 1, sizeof *h * (size_t)(s->nh - b->hand - 1));
        s->nh++;
        h[1] = (BjHand){.n = 1, .bet = h->bet, .split = true};
        h[1].c[0] = h->c[1];
        h->n = 1; h->split = true;
        break;
    }
    next_hand(b);
}

BjMove bj_basic(const Blackjack *b)
{
    const BjHand *h = &b->s[b->seat].h[b->hand];
    int up = value(b->d[0]);
    bool soft;
    int t = bj_total(h->c, h->n, &soft);
    bool dbl = bj_can(b, BJ_DOUBLE), low = up >= 2 && up <= 6;

    if (bj_can(b, BJ_SURRENDER) && !soft && !(value(h->c[0]) == 8 && value(h->c[1]) == 8)) {
        if (t == 16 && up >= 9) return BJ_SURRENDER;
        if (t == 15 && up == 10) return BJ_SURRENDER;
    }
    if (bj_can(b, BJ_SPLIT)) {
        switch (value(h->c[0])) {
        case 11: case 8: return BJ_SPLIT;
        case 9: if (up <= 9 && up != 7) return BJ_SPLIT; break;
        case 7: if (up <= 7) return BJ_SPLIT; break;
        case 6: if (low) return BJ_SPLIT; break;
        case 4: if (up == 5 || up == 6) return BJ_SPLIT; break;
        case 3: case 2: if (up <= 7) return BJ_SPLIT; break;
        default: break;
        }
    }
    if (soft) {
        if (t >= 19) return BJ_STAND;
        if (t == 18) {
            if (dbl && up >= 3 && up <= 6) return BJ_DOUBLE;
            return up <= 8 ? BJ_STAND : BJ_HIT;
        }
        if (dbl && ((t == 17 && up >= 3 && up <= 6) || (t >= 15 && t < 17 && up >= 4 && up <= 6)
                 || (t >= 13 && t < 15 && (up == 5 || up == 6)))) return BJ_DOUBLE;
        return BJ_HIT;
    }
    if (t >= 17) return BJ_STAND;
    if (t >= 13) return low ? BJ_STAND : BJ_HIT;
    if (t == 12) return up >= 4 && up <= 6 ? BJ_STAND : BJ_HIT;
    if (dbl && ((t == 11 && up <= 10) || (t == 10 && up <= 9) || (t == 9 && up >= 3 && up <= 6))) return BJ_DOUBLE;
    return BJ_HIT;
}
