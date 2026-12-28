/* Cards, random numbers and poker hand ranking. */
#ifndef CARDS_H
#define CARDS_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef uint8_t Card;                 /* rank * 4 + suit */
enum { CLUBS, DIAMONDS, HEARTS, SPADES };
#define RANK(c) ((c) >> 2)            /* 0 = two ... 12 = ace */
#define SUIT(c) ((c) & 3)
#define MKCARD(r, s) ((Card)((r) * 4 + (s)))
#define NOCARD 255

typedef struct { uint64_t s[4]; } Rng;
void rng_seed(Rng *r, uint64_t seed); /* repeatable, for tests */
void rng_seed_system(Rng *r);         /* 256 bits from Windows */
uint64_t rng_next(Rng *r);
int rng_int(Rng *r, int n);           /* unbiased, 0 .. n-1 */
float rng_f(Rng *r);                  /* 0 <= x < 1 */
void shuffle(Rng *r, Card *c, int n);

enum { HIGH_CARD, PAIR, TWO_PAIR, TRIPS, STRAIGHT, FLUSH, FULL_HOUSE, QUADS, STRAIGHT_FLUSH };
/* Best five of n (5..7) cards. Bigger is better, equal is a tie. */
uint32_t eval_cards(const Card *c, int n);
#define CATEGORY(score) ((int)((score) >> 20))
void hand_name(uint32_t score, char *out, size_t cap);
/* Bit i is set when card i belongs to the best five. */
unsigned best_five(const Card *c, int n);

/* Strength order of starting hands: 0 = aces ... 1 = the worst. */
float preflop_pct(Card a, Card b);
#endif
