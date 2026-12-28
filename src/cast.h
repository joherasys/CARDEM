/* The people you meet at the tables. */
#ifndef CAST_H
#define CAST_H
#include "art.h"
#include "bot.h"
typedef struct {
    const char *name;
    int tier;                         /* 0 recreational, 1 regular, 2 strong */
    Style st;
    int voice;
    Look look;
} Character;
#define NCAST 24
extern const Character cast[NCAST];
enum { SAY_HELLO, SAY_WIN, SAY_LOSE, SAY_STEAL, SAY_FOLD, SAY_RAISE, SAY_BUST, SAY_BJ_WIN, SAY_BJ_BUST, SAY_DEALER, SAY_COUNT };
const char *cast_line(int who, int what, Rng *r);
#endif
