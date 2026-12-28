#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include "cards.h"

static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

uint64_t rng_next(Rng *r)             /* xoshiro256** */
{
    uint64_t *s = r->s, res = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t; s[3] = rotl(s[3], 45);
    return res;
}

void rng_seed(Rng *r, uint64_t x)
{
    for (int i = 0; i < 4; i++) {
        uint64_t z = (x += 0x9e3779b97f4a7c15u);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
        r->s[i] = z ^ (z >> 31);
    }
}

void rng_seed_system(Rng *r)
{
    if (BCryptGenRandom(NULL, (PUCHAR)r->s, sizeof r->s, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        rng_seed(r, (uint64_t)t.QuadPart ^ ((uint64_t)GetCurrentProcessId() << 40));
    }
}

int rng_int(Rng *r, int n)
{
    uint32_t bound = (uint32_t)n, limit = (0u - bound) % bound, x;
    do x = (uint32_t)(rng_next(r) >> 32); while (x < limit);
    return (int)(x % bound);
}

float rng_f(Rng *r) { return (float)(rng_next(r) >> 40) * (1.0f / 16777216.0f); }

void shuffle(Rng *r, Card *c, int n)
{
    for (int i = n - 1; i > 0; i--) {
        int j = rng_int(r, i + 1);
        Card t = c[i]; c[i] = c[j]; c[j] = t;
    }
}

static int top(unsigned m) { return 31 - __builtin_clz(m); }

static int straight_top(unsigned m)   /* -1 when there is none */
{
    unsigned x = (m << 1) | (m >> 12 & 1);
    x &= x >> 1 & x >> 2 & x >> 3 & x >> 4;
    return x ? top(x) + 3 : -1;
}

static uint32_t pack(unsigned m, int n, int shift)
{
    uint32_t v = 0;
    while (n-- > 0 && m) { int t = top(m); m ^= 1u << t; v |= (uint32_t)t << shift; shift -= 4; }
    return v;
}

uint32_t eval_cards(const Card *c, int n)
{
    unsigned one = 0, two = 0, three = 0, four = 0, suit[4] = {0};
    for (int i = 0; i < n; i++) {
        unsigned b = 1u << RANK(c[i]);
        four |= three & b; three |= two & b; two |= one & b; one |= b;
        suit[SUIT(c[i])] |= b;
    }
    unsigned fl = 0;
    for (int s = 0; s < 4; s++) if (__builtin_popcount(suit[s]) >= 5) fl = suit[s];
    if (fl) {
        int t = straight_top(fl);
        if (t >= 0) return (uint32_t)STRAIGHT_FLUSH << 20 | (uint32_t)t << 16;
    }
    if (four) {
        int t = top(four);
        return (uint32_t)QUADS << 20 | (uint32_t)t << 16 | pack(one & ~(1u << t), 1, 12);
    }
    if (three) {
        int t = top(three);
        unsigned rest = two & ~(1u << t);
        if (rest) return (uint32_t)FULL_HOUSE << 20 | (uint32_t)t << 16 | (uint32_t)top(rest) << 12;
    }
    if (fl) return (uint32_t)FLUSH << 20 | pack(fl, 5, 16);
    int st = straight_top(one);
    if (st >= 0) return (uint32_t)STRAIGHT << 20 | (uint32_t)st << 16;
    if (three) {
        int t = top(three);
        return (uint32_t)TRIPS << 20 | (uint32_t)t << 16 | pack(one & ~(1u << t), 2, 12);
    }
    if (two) {
        int a = top(two);
        unsigned rest = two & ~(1u << a);
        if (rest) {
            int b = top(rest);
            return (uint32_t)TWO_PAIR << 20 | (uint32_t)a << 16 | (uint32_t)b << 12
                 | pack(one & ~(1u << a) & ~(1u << b), 1, 8);
        }
        return (uint32_t)PAIR << 20 | (uint32_t)a << 16 | pack(one & ~(1u << a), 3, 12);
    }
    return pack(one, 5, 16);
}

void hand_name(uint32_t v, char *out, size_t cap)
{
    static const char *one[] = {"two","three","four","five","six","seven","eight","nine","ten",
        "jack","queen","king","ace"};
    static const char *many[] = {"twos","threes","fours","fives","sixes","sevens","eights","nines",
        "tens","jacks","queens","kings","aces"};
    int a = v >> 16 & 15, b = v >> 12 & 15;
    switch (CATEGORY(v)) {
    case STRAIGHT_FLUSH:
        if (a == 12) snprintf(out, cap, "a royal flush");
        else snprintf(out, cap, "a straight flush, %s high", one[a]);
        break;
    case QUADS:      snprintf(out, cap, "four %s", many[a]); break;
    case FULL_HOUSE: snprintf(out, cap, "a full house, %s full of %s", many[a], many[b]); break;
    case FLUSH:      snprintf(out, cap, "a flush, %s high", one[a]); break;
    case STRAIGHT:   snprintf(out, cap, "a straight, %s high", one[a]); break;
    case TRIPS:      snprintf(out, cap, "three %s", many[a]); break;
    case TWO_PAIR:   snprintf(out, cap, "two pair, %s and %s", many[a], many[b]); break;
    case PAIR:       snprintf(out, cap, "a pair of %s", many[a]); break;
    default:         snprintf(out, cap, "%s high", one[a]); break;
    }
}

unsigned best_five(const Card *c, int n)
{
    uint32_t want = eval_cards(c, n);
    for (unsigned m = 0; m < 1u << n; m++) {
        if (__builtin_popcount(m) != 5) continue;
        Card h[5]; int k = 0;
        for (int i = 0; i < n; i++) if (m >> i & 1) h[k++] = c[i];
        if (eval_cards(h, 5) == want) return m;
    }
    return 0;
}

static float chen(int hi, int lo, bool suited)
{
    static const float pts[13] = {1, 1.5f, 2, 2.5f, 3, 3.5f, 4, 4.5f, 5, 6, 7, 8, 10};
    if (hi == lo) return pts[hi] * 2 < 5 ? 5 + hi * 0.1f : pts[hi] * 2;
    static const float gap[13] = {0, 0, 1, 2, 4, 5, 5, 5, 5, 5, 5, 5, 5};
    int d = hi - lo;
    float v = pts[hi] + (suited ? 2 : 0) - gap[d];
    if (d <= 2 && hi < 10) v += 1;
    return v + hi * 0.02f + lo * 0.05f;
}

float preflop_pct(Card a, Card b)
{
    static float table[13][13];       /* [hi][lo] suited, [lo][hi] offsuit */
    static bool ready;
    if (!ready) {
        for (int i = 0; i < 13; i++) for (int j = 0; j < 13; j++) {
            float me = chen(i > j ? i : j, i > j ? j : i, i > j);
            int better = 0;
            for (int x = 0; x < 13; x++) for (int y = 0; y < 13; y++)
                if (chen(x > y ? x : y, x > y ? y : x, x > y) > me)
                    better += x == y ? 6 : x > y ? 4 : 12;
            table[i][j] = (float)better / 1326.0f;
        }
        ready = true;
    }
    int hi = RANK(a), lo = RANK(b);
    if (hi < lo) { int t = hi; hi = lo; lo = t; }
    return SUIT(a) == SUIT(b) ? table[hi][lo] : table[lo][hi];
}
