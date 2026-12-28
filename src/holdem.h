/* No-limit Texas Hold'em rules. Knows nothing about drawing or time: every
   thing that happens is queued as an event for the table to play back. */
#ifndef HOLDEM_H
#define HOLDEM_H
#include "cards.h"

#define SEATS 6
#define CHIP 100                      /* money is in cents; the smallest poker chip is $1 */

typedef enum { ACT_FOLD, ACT_CHECK, ACT_CALL, ACT_BET, ACT_RAISE } ActType;
typedef struct { ActType type; int64_t to; } Action;   /* to = total bet on this street */

typedef enum {
    HE_BLIND, HE_HOLE, HE_ACT, HE_GATHER, HE_BURN, HE_BOARD, HE_REFUND,
    HE_SHOW, HE_MUCK, HE_RAKE, HE_WIN, HE_END
} HEventType;
typedef struct {
    HEventType type;
    int seat, a;                      /* a: action type, card index or pot number */
    Card card;
    bool allin;
    int64_t amt, to;
    uint32_t score;                   /* HE_WIN: 0 when nobody had to show */
} HEvent;

typedef struct {
    bool used, waiting;               /* waiting: sits out until the big blind arrives */
    int64_t stack, bet, total;
    bool dealt, folded, allin, acted, shown;
    int64_t acted_to;
    Card hole[2];
    int pf;                           /* this hand: 0 nothing, 1 called, 2 raised, 3 re-raised */
    int bets_post, calls_post;
    int n_hands, n_vpip, n_pfr, n_bets, n_calls, n_folds;   /* what the table has seen */
    bool vpip_now, pfr_now;
} HSeat;

typedef struct { int64_t amt; unsigned who; } Pot;

typedef struct {
    HSeat s[SEATS];
    int button, sb_seat, bb_seat, hands;
    int64_t sb, bb;
    bool tournament;                  /* no rake */
    Card deck[52]; int top;
    Card board[5]; int nboard;
    int64_t cur_bet, last_raise;
    int to_act, aggressor, raises;
    bool playing, tabled;
    Rng rng;
    HEvent ev[128]; int ev_head, ev_tail;
} Holdem;

typedef struct { int64_t to_call, min_to, max_to; bool can_raise; } Legal;

void he_init(Holdem *h, int64_t sb, int64_t bb, bool tournament);
bool he_start(Holdem *h);             /* false when fewer than two can play */
Legal he_legal(const Holdem *h);
void he_act(Holdem *h, Action a);     /* illegal amounts are corrected */
bool he_event(Holdem *h, HEvent *out);
int64_t he_pot(const Holdem *h);      /* everything bet in this hand */
int he_pots(const Holdem *h, Pot out[SEATS]);
int he_live(const Holdem *h);
#endif
