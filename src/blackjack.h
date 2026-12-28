/* Six-deck blackjack, Vegas Strip rules: 3:2, dealer stands on all 17s, dealer
   peeks, double any two cards, double after split, late surrender, split to
   four hands, one card on split aces. Events work as in holdem.h. */
#ifndef BLACKJACK_H
#define BLACKJACK_H
#include "cards.h"

#define BJ_SEATS 5
#define BJ_HANDS 4
#define SHOE 312

typedef enum { BJ_HIT, BJ_STAND, BJ_DOUBLE, BJ_SPLIT, BJ_SURRENDER } BjMove;
typedef enum { BR_NONE, BR_LOSE, BR_BUST, BR_PUSH, BR_WIN, BR_BLACKJACK, BR_SURRENDER } BjResult;
typedef enum {
    BE_SHUFFLE, BE_BURN, BE_CARD, BE_PEEK, BE_INSURE, BE_INSURE_RESULT, BE_MOVE, BE_SPLIT,
    BE_REVEAL, BE_RESULT, BE_CUTCARD, BE_END
} BEventType;
typedef struct {
    BEventType type;
    int seat, hand, a;                /* seat -1 is the dealer; a: card index, move or result */
    Card card;
    int64_t amt;                      /* chips moved: extra bet, or total returned */
} BEvent;

typedef struct {
    Card c[22]; int n;
    int64_t bet;
    bool doubled, split, done;
    BjResult result;
} BjHand;
typedef struct {
    int64_t bank, bet, insurance;     /* bet: this round's opening bet, 0 = sitting out */
    bool asked;
    BjHand h[BJ_HANDS]; int nh;
} BjSeat;
typedef enum { BP_BET, BP_INSURANCE, BP_PLAY } BjPhase;
typedef struct {
    BjSeat s[BJ_SEATS];               /* seat 0 is first base, on the dealer's left */
    Card d[22]; int nd;
    Card shoe[SHOE]; int pos, cut;
    bool need_shuffle;
    BjPhase phase;
    int seat, hand;
    Rng rng;
    BEvent ev[256]; int ev_head, ev_tail;
} Blackjack;

void bj_init(Blackjack *b);
bool bj_deal(Blackjack *b);           /* uses each seat's bet; false when nobody bet */
void bj_insure(Blackjack *b, int seat, bool yes);
bool bj_can(const Blackjack *b, BjMove m);
void bj_move(Blackjack *b, BjMove m);
bool bj_event(Blackjack *b, BEvent *out);
int bj_total(const Card *c, int n, bool *soft);
BjMove bj_basic(const Blackjack *b);  /* basic strategy for the hand being played */
#endif
