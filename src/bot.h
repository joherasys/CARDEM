/* Computer poker players. A bot is given a BotView, which holds only what a
   person in that seat could see. It never receives the Holdem state. */
#ifndef BOT_H
#define BOT_H
#include "holdem.h"

typedef struct {
    float loose;                      /* share of hands it likes to play, 0.15 .. 0.6 */
    float aggr, bluff, sticky, skill; /* 0 .. 1 */
} Style;

typedef struct {
    bool live, allin;
    int64_t stack, bet;
    int pf, bets_post, calls_post, hands;
    float vpip, pfr;
} BotOpp;

typedef struct {
    Card hole[2], board[5];
    int nboard, me, nlive, behind, dealt, raises, limpers;
    int64_t pot, stack, my_bet, bb, cur_bet;
    Legal legal;
    bool was_raiser, last_to_act, in_bb, tournament;
    BotOpp opp[SEATS];
} BotView;

typedef struct { Action act; float think; bool bluffing; } Decision;

void bot_view(const Holdem *h, int seat, BotView *v);
Decision bot_decide(const BotView *v, const Style *st, float tilt, Rng *rng);
/* Chance to win the pot, given only the view. realism 0 = random hands. */
float bot_equity(const BotView *v, float realism, int trials, Rng *rng);
#endif
