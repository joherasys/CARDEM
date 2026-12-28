#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "art.h"

#define PI 3.14159265f
bool art_four_color;
int art_back;

/* ---- sprite cache ------------------------------------------------------ */

typedef struct { uint64_t key; Bmp *b; } Slot;
#define SLOTS 1024
static Slot cache[SLOTS]; static int ncache;

void art_reset(void)
{
    for (int i = 0; i < SLOTS; i++) bmp_free(cache[i].b);
    memset(cache, 0, sizeof cache);
    ncache = 0;
}
static Slot *slot(uint64_t key)
{
    if (ncache > SLOTS * 3 / 4) art_reset();
    uint32_t i = (uint32_t)((key * 0x9e3779b97f4a7c15u) >> 54);
    while (cache[i].b && cache[i].key != key) i = (i + 1) % SLOTS;
    if (!cache[i].b) { cache[i].key = key; ncache++; }
    return &cache[i];
}
#define KEY(kind, a, px) ((uint64_t)(kind) << 56 | (uint64_t)(a) << 16 | (uint64_t)(px))
enum { K_CARD = 1, K_SHADOW, K_CHIP, K_FACE, K_BUTTON };

/* Draw into a new bitmap with its own coordinates */
typedef struct { Bmp *to; Mat m; } Saved;
static Saved begin(Bmp *b, float scale)
{
    Saved s = {g_to, g_m};
    g_to = b; g_m = (Mat){scale, 0, 0, scale, 0, 0};
    return s;
}
static void end(Saved s) { g_to = s.to; g_m = s.m; }

/* ---- suits and cards --------------------------------------------------- */

static void suit_path(int suit)       /* centred, about one unit high */
{
    switch (suit) {
    case DIAMONDS:
        p_move(0, -0.52f); p_quad(0.16f, -0.2f, 0.39f, 0); p_quad(0.16f, 0.2f, 0, 0.52f);
        p_quad(-0.16f, 0.2f, -0.39f, 0); p_quad(-0.16f, -0.2f, 0, -0.52f); p_close();
        break;
    case HEARTS:
        p_move(0, 0.5f); p_cubic(-0.1f, 0.26f, -0.47f, 0.08f, -0.47f, -0.2f);
        p_cubic(-0.47f, -0.55f, -0.06f, -0.55f, 0, -0.24f);
        p_cubic(0.06f, -0.55f, 0.47f, -0.55f, 0.47f, -0.2f); p_cubic(0.47f, 0.08f, 0.1f, 0.26f, 0, 0.5f); p_close();
        break;
    case SPADES:
        p_move(0, -0.52f); p_cubic(0.1f, -0.28f, 0.46f, -0.08f, 0.46f, 0.17f);
        p_cubic(0.46f, 0.42f, 0.14f, 0.42f, 0.05f, 0.21f);
        p_quad(0.06f, 0.42f, 0.2f, 0.5f); p_line(-0.2f, 0.5f); p_quad(-0.06f, 0.42f, -0.05f, 0.21f);
        p_cubic(-0.14f, 0.42f, -0.46f, 0.42f, -0.46f, 0.17f); p_cubic(-0.46f, -0.08f, -0.1f, -0.28f, 0, -0.52f); p_close();
        break;
    default:
        p_ellipse(0, -0.27f, 0.225f, 0.225f); p_ellipse(-0.25f, 0.09f, 0.225f, 0.225f); p_ellipse(0.25f, 0.09f, 0.225f, 0.225f);
        p_ellipse(0, 0, 0.12f, 0.14f);
        p_move(-0.04f, 0); p_line(0.04f, 0); p_quad(0.05f, 0.4f, 0.19f, 0.5f); p_line(-0.19f, 0.5f);
        p_quad(-0.05f, 0.4f, -0.04f, 0); p_close();
        break;
    }
}
void draw_suit(int suit, float x, float y, float size, Color c)
{
    Mat m = g_m;
    m_translate(x, y); m_scale(size, size);
    suit_path(suit);
    g_m = m;
    p_fill(solid(c));
}
static Color suit_color(int s)
{
    if (art_four_color) return (Color[]){0xff17803d, 0xff1f5fc4, 0xffc8142c, 0xff15161a}[s];
    return s == HEARTS || s == DIAMONDS ? 0xffc8142c : 0xff15161a;
}
static void pip(int suit, float x, float y, float size, bool down, Color c)
{
    Mat m = g_m;
    m_translate(x, y); m_scale(size, down ? -size : size);
    suit_path(suit);
    g_m = m;
    p_fill(solid(c));
}

#define RED 0xffc4202e
#define BLUE 0xff23418c
#define GOLD 0xfff0bd35
#define INK 0xff1b1a1e
#define SKIN 0xfff7dfc6
#define IVORY 0xfffffdf6

static void lozenges(float x, float y0, float y1, float size, Color a, Color b)
{
    for (float y = y0; y < y1; y += size * 1.5f) {
        float d[] = {x, y - size * 0.75f, x + size / 2, y, x, y + size * 0.75f, x - size / 2, y};
        p_poly(d, 4); p_fill_stroke(solid(a), 0.8f, solid(INK));
        p_ellipse(x, y, size * 0.13f, size * 0.18f); p_fill(solid(b));
    }
}
static void fist(float x, float y)
{
    p_rrect(x - 9, y - 8, 18, 16, 6); p_fill_stroke(solid(SKIN), 1.1f, solid(INK));
    for (int i = 0; i < 3; i++) { p_move(x - 8, y - 4 + (float)i * 4); p_line(x + 3, y - 4 + (float)i * 4); p_stroke(0.8f, solid(INK)); }
}

/* The upper half of a court card: 160 wide, 140 high */
static void court(int rank, int suit)
{
    bool king = rank == 11, queen = rank == 10, red = suit == HEARTS || suit == DIAMONDS;
    Color A = red ? RED : BLUE, B = red ? BLUE : RED;
    if (suit == CLUBS) { A = 0xff2b2f3a; B = RED; }
    if (suit == DIAMONDS) { A = 0xffd06a1e; B = BLUE; }
    Color hair = king ? (suit == SPADES || suit == CLUBS ? 0xff6d5a48 : 0xffd9d2c4)
        : queen ? (red ? 0xffc98a2b : 0xff4a2f20) : (suit == HEARTS || suit == CLUBS ? 0xffdca53a : 0xff7a4a26);
    Paint ink = solid(INK);

    p_rrect(-2, -2, 164, 144, 0); p_fill(linear(0, 0, 0xfffffbee, 0, 140, 0xfff6ecd2));

    /* sword, or staff */
    if (king) {
        p_move(129, 104); p_line(127, 14); p_line(132, 2); p_line(137, 14); p_line(135, 104); p_close();
        p_fill_stroke(linear(127, 0, 0xffeef3f8, 137, 0, 0xff93a2b4), 1, ink);
        draw_line(132, 10, 132, 100, 0.8f, 0xff66758a);
        p_rrect(116, 92, 32, 6, 3); p_fill_stroke(solid(GOLD), 1, ink);
    } else if (!queen) {
        p_rrect(129, 22, 6, 90, 2); p_fill_stroke(linear(129, 0, 0xffb9803f, 135, 0, 0xff70451c), 1, ink);
        p_move(132, 2); p_line(138, 22); p_line(126, 22); p_close(); p_fill_stroke(solid(0xffdfe6ee), 1, ink);
        p_move(135, 24); p_cubic(152, 18, 156, 34, 148, 46); p_quad(144, 36, 135, 40); p_close();
        p_fill_stroke(solid(0xffc4d0dc), 1, ink);
    }

    /* hair behind the head */
    if (queen) {
        p_move(80, 22); p_cubic(44, 20, 46, 70, 42, 100); p_quad(60, 112, 80, 98); p_quad(100, 112, 118, 100);
        p_cubic(114, 70, 116, 20, 80, 22); p_close(); p_fill_stroke(solid(hair), 1.1f, ink);
        for (int i = 0; i < 3; i++) for (int s = -1; s <= 1; s += 2) {
            float o = (float)i * 4;
            p_move(80 + (float)s * (22 + o), 50); p_cubic(80 + (float)s * (31 + o), 66, 80 + (float)s * (22 + o), 82, 80 + (float)s * (28 + o), 97);
            p_stroke(0.9f, solid(mix(hair, INK, 0.55f)));
        }
    } else {
        float low = king ? 82 : 78;
        p_move(80, 26); p_cubic(48, 26, 52, 54, 49, low - 8); p_cubic(46, low + 6, 60, low + 6, 62, low - 4);
        p_line(98, low - 4); p_cubic(100, low + 6, 114, low + 6, 111, low - 8); p_cubic(108, 54, 112, 26, 80, 26); p_close();
        p_fill_stroke(solid(hair), 1.1f, ink);
        for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 2; i++) {
            float o = (float)i * 5;
            p_move(80 + (float)s * (22 + o), 42); p_quad(80 + (float)s * (27 + o), 60, 80 + (float)s * (23 + o), low - 4);
            p_stroke(0.9f, solid(mix(hair, INK, 0.55f)));
        }
    }

    /* robe */
    p_move(62, 88); p_cubic(34, 92, 10, 104, 3, 142); p_line(157, 142); p_cubic(150, 104, 126, 92, 98, 88); p_close();
    p_fill_stroke(solid(A), 1.3f, ink);
    for (int s = -1; s <= 1; s += 2) {
        float f = (float)s;
        p_move(80 + f * 30, 92); p_cubic(80 + f * 48, 104, 80 + f * 50, 122, 80 + f * 46, 142);
        p_line(80 + f * 60, 142); p_cubic(80 + f * 63, 122, 80 + f * 58, 106, 80 + f * 42, 95); p_close();
        p_fill_stroke(solid(GOLD), 0.9f, ink);
        for (int i = 0; i < 4; i++) {
            float t = (float)i / 3, x = 80 + f * (43 + 10 * sinf(t * 2.0f)), y = 100 + t * 36;
            p_ellipse(x, y, 2.3f, 2.3f); p_fill(solid(B));
        }
        for (int i = 0; i < 3; i++) {
            float o = (float)i * 6;
            p_move(80 + f * (62 + o), 108 + o * 1.4f); p_quad(80 + f * (67 + o * 0.7f), 124, 80 + f * (66 + o * 0.6f), 142);
            p_stroke(1.4f, solid(i & 1 ? IVORY : GOLD));
        }
    }
    p_move(66, 86); p_line(94, 86); p_line(101, 142); p_line(59, 142); p_close();
    p_fill_stroke(solid(B), 1.1f, ink);
    lozenges(80, 112, 146, 16, GOLD, A);
    draw_line(68, 92, 63, 142, 1.6f, GOLD); draw_line(92, 92, 97, 142, 1.6f, GOLD);

    /* neck and collar */
    p_rrect(71, 70, 18, 24, 5); p_fill_stroke(solid(mix(SKIN, 0xffc98f66, 0.25f)), 1, ink);
    if (king) {
        p_move(52, 88); p_quad(80, 112, 108, 88); p_line(114, 98); p_quad(80, 128, 46, 98); p_close();
        p_fill_stroke(solid(IVORY), 1.1f, ink);
        for (int i = 0; i < 6; i++) {
            float t = ((float)i + 0.5f) / 6, x = 51 + 58 * t, y = 95 + 14 * sinf(t * PI);
            p_ellipse(x, y, 1.4f, 2.8f); p_fill(ink);
        }
    } else {
        p_move(64, 86); p_quad(80, 100, 96, 86); p_line(99, 92); p_quad(80, 110, 61, 92); p_close();
        p_fill_stroke(solid(queen ? GOLD : IVORY), 1, ink);
        if (queen) for (int i = 0; i < 5; i++) { float t = (float)i / 4; p_ellipse(65 + 30 * t, 92 + 7 * sinf(t * PI), 1.7f, 1.7f); p_fill(solid(RED)); }
    }

    /* head */
    p_move(61, 44); p_cubic(60, 66, 66, 80, 80, 82); p_cubic(94, 80, 100, 66, 99, 44); p_cubic(98, 28, 62, 28, 61, 44); p_close();
    p_fill_stroke(solid(SKIN), 1.2f, ink);
    p_ellipse(68, 63, 4, 3); p_ellipse(92, 63, 4, 3); p_fill(solid(0x50e0705a));
    for (int s = -1; s <= 1; s += 2) {
        float x = 80 + (float)s * 8.5f;
        p_move(x - 5.5f, 47.5f); p_quad(x, 43.5f, x + 5.5f, 47.5f); p_stroke(1.5f, solid(king ? mix(hair, INK, 0.5f) : INK));
        p_move(x - 5, 53); p_quad(x, 48.5f, x + 5, 53); p_quad(x, 56, x - 5, 53); p_close(); p_fill_stroke(solid(0xffffffff), 0.9f, ink);
        p_ellipse(x - 0.8f, 52.4f, 2, 2.3f); p_fill(solid(red ? 0xff2a4f8f : 0xff3b2a1c));
    }
    p_move(82, 50); p_cubic(82, 58, 86, 62, 84, 64.5f); p_quad(81, 66, 78, 64.5f); p_stroke(1.1f, ink);
    p_move(74, 71); p_quad(77, 69, 80, 70.5f); p_quad(83, 69, 86, 71); p_quad(80, queen ? 76 : 74, 74, 71); p_close();
    p_fill_stroke(solid(0xffc83a3a), 0.6f, ink);

    if (king) {
        p_move(61, 60); p_cubic(62, 74, 68, 70, 72, 67.5f); p_quad(80, 65, 88, 67.5f); p_cubic(92, 70, 98, 74, 99, 60);
        p_cubic(103, 84, 92, 92, 86, 104); p_quad(80, 98, 74, 104); p_cubic(68, 92, 57, 84, 61, 60); p_close();
        p_move(75, 72); p_quad(80, 75.5f, 85, 72); p_quad(80, 70, 75, 72); p_close();
        p_fill_stroke(solid(hair), 1, ink);
        for (int i = -2; i <= 2; i++) {
            p_move(80 + (float)i * 5, 78); p_quad(80 + (float)i * 6, 86, 80 + (float)i * 3, 95);
            p_stroke(0.8f, solid(mix(hair, INK, 0.5f)));
        }
    }

    /* crown, coronet, or cap */
    if (king) {
        p_move(57, 38); p_line(50, 14); p_line(63, 24); p_line(66, 7); p_line(75, 21); p_line(80, 3); p_line(85, 21);
        p_line(94, 7); p_line(97, 24); p_line(110, 14); p_line(103, 38); p_quad(80, 32, 57, 38); p_close();
        p_fill_stroke(linear(50, 0, 0xffffd95e, 110, 0, 0xffdc9a1c), 1.2f, ink);
        static const float tip[] = {50, 13, 66, 6, 80, 3, 94, 6, 110, 13};
        for (int i = 0; i < 5; i++) { p_ellipse(tip[i * 2], tip[i * 2 + 1], 2.8f, 2.8f); p_fill_stroke(solid(i & 1 ? BLUE : RED), 0.8f, ink); }
        p_move(56, 39); p_quad(80, 33, 104, 39); p_line(103, 45); p_quad(80, 39, 57, 45); p_close(); p_fill_stroke(solid(RED), 1, ink);
        for (int i = 0; i < 5; i++) { float t = (float)i / 4; p_ellipse(62 + 36 * t, 42 - 3 * sinf(t * PI), 1.7f, 1.7f); p_fill(solid(GOLD)); }
    } else if (queen) {
        p_move(60, 34); p_line(56, 16); p_quad(64, 24, 68, 12); p_quad(75, 22, 80, 6); p_quad(85, 22, 92, 12);
        p_quad(96, 24, 104, 16); p_line(100, 34); p_quad(80, 28, 60, 34); p_close();
        p_fill_stroke(linear(56, 0, 0xffffdf6e, 104, 0, 0xffdc9a1c), 1.1f, ink);
        static const float tip[] = {56, 15, 68, 11, 80, 5, 92, 11, 104, 15};
        for (int i = 0; i < 5; i++) { p_ellipse(tip[i * 2], tip[i * 2 + 1], 2.3f, 2.3f); p_fill_stroke(solid(IVORY), 0.8f, ink); }
        p_move(59, 35); p_quad(80, 29, 101, 35); p_line(100, 40); p_quad(80, 34, 60, 40); p_close(); p_fill_stroke(solid(A), 0.9f, ink);
    } else {
        p_move(55, 36); p_cubic(44, 24, 58, 8, 80, 10); p_cubic(104, 8, 118, 22, 105, 36); p_quad(80, 26, 55, 36); p_close();
        p_fill_stroke(solid(A), 1.2f, ink);
        p_move(56, 37); p_quad(80, 27, 104, 37); p_line(103, 43); p_quad(80, 34, 57, 43); p_close(); p_fill_stroke(solid(GOLD), 1, ink);
        p_move(98, 28); p_cubic(112, 18, 116, 4, 108, -1); p_cubic(100, 4, 94, 14, 94, 28); p_close(); p_fill_stroke(solid(IVORY), 1, ink);
        p_move(96, 28); p_quad(104, 16, 107, 3); p_stroke(0.8f, ink);
    }

    /* hands */
    if (queen) {
        draw_line(128, 118, 124, 72, 2, 0xff3c7a3a);
        p_move(126, 98); p_quad(140, 90, 142, 98); p_quad(134, 104, 126, 98); p_close(); p_fill_stroke(solid(0xff4f9a4a), 0.8f, ink);
        for (int i = 0; i < 6; i++) { float t = (float)i * PI / 3; p_ellipse(124 + 7 * cosf(t), 66 + 7 * sinf(t), 5.2f, 5.2f); p_fill_stroke(solid(red ? RED : IVORY), 0.8f, ink); }
        p_ellipse(124, 66, 4, 4); p_fill_stroke(solid(GOLD), 0.8f, ink);
        fist(128, 116);
    } else fist(132, king ? 107 : 104);
}

static const float PX[3] = {80, 125, 170};
static void pips(int rank, int suit, Color c)
{
    /* column, height as a share of the pip area */
    static const float layout[11][20] = {
        {1, 0, 1, 1}, {1, 0, 1, 0.5f, 1, 1}, {0, 0, 2, 0, 0, 1, 2, 1}, {0, 0, 2, 0, 1, 0.5f, 0, 1, 2, 1},
        {0, 0, 2, 0, 0, 0.5f, 2, 0.5f, 0, 1, 2, 1}, {0, 0, 2, 0, 1, 0.25f, 0, 0.5f, 2, 0.5f, 0, 1, 2, 1},
        {0, 0, 2, 0, 1, 0.25f, 0, 0.5f, 2, 0.5f, 1, 0.75f, 0, 1, 2, 1},
        {0, 0, 2, 0, 0, 0.3333f, 2, 0.3333f, 1, 0.5f, 0, 0.6667f, 2, 0.6667f, 0, 1, 2, 1},
        {0, 0, 2, 0, 1, 0.1667f, 0, 0.3333f, 2, 0.3333f, 0, 0.6667f, 2, 0.6667f, 1, 0.8333f, 0, 1, 2, 1}};
    for (int i = 0; i < rank + 2; i++) {
        float t = layout[rank][i * 2 + 1];
        pip(suit, PX[(int)layout[rank][i * 2]], 66 + t * 218, 50, t > 0.51f, c);
    }
}

static void card_front(Card card)     /* 250 x 350 */
{
    static const char *idx[13] = {"2","3","4","5","6","7","8","9","10","J","Q","K","A"};
    int r = RANK(card), s = SUIT(card);
    Color c = suit_color(s);
    if (r >= 9 && r <= 11) {
        float k = g_m.a;
        Bmp *half = bmp_new((int)(156 * k + 0.5f), (int)(145 * k + 0.5f));
        Saved sv = begin(half, k);
        m_scale(156 / 160.0f, 145 / 140.0f);
        court(r, s);
        pip(s, 24, 26, 36, false, c);
        end(sv);
        int x0 = (int)(47 * k + 0.5f), y0 = (int)(175 * k + 0.5f) - half->h;
        for (int y = 0; y < half->h; y++) for (int x = 0; x < half->w; x++) {
            uint32_t v = half->px[y * half->w + x];
            int y2 = y0 + 2 * half->h - 1 - y, x2 = x0 + half->w - 1 - x;
            if (y0 + y >= 0 && x0 + x < g_to->w) g_to->px[(y0 + y) * g_to->w + x0 + x] = v;
            if (y2 < g_to->h && x2 >= 0) g_to->px[y2 * g_to->w + x2] = v;
        }
        bmp_free(half);
        draw_line(47, 175, 203, 175, 1.2f, INK);
        p_rrect(47, 30, 156, 290, 2); p_stroke(2, solid(0xff23418c));
    } else if (r == 12) {
        pip(s, 125, 175, s == SPADES ? 158 : 84, false, c);
        if (s == SPADES) {
            pip(s, 125, 171, 112, false, 0xfffdfcf8);
            pip(s, 125, 170, 92, false, c);
            pip(s, 125, 172, 34, false, 0xfffdfcf8);
        }
    } else pips(r, s, c);
    for (int k = 0; k < 2; k++) {
        Mat m = g_m;
        if (k) { m_translate(250, 350); m_scale(-1, -1); }
        if (r == 8) {                 /* squeeze the ten so it fits */
            Mat q = g_m;
            m_translate(27, 54); m_scale(0.68f, 1);
            p_text(F_CARD, 56, 0, 0, CENTER, "10");
            g_m = q;
        } else p_text(F_CARD, 56, 27, 54, CENTER, idx[r]);
        p_fill(solid(c));
        pip(s, 27, 78, 33, false, c);
        g_m = m;
    }
}

static void card_back(void)
{
    Color a = art_back ? 0xff1d3a7e : 0xff9e1b28, b = art_back ? 0xff16295c : 0xff74101b, line = 0xfff3e6cf;
    p_rrect(14, 14, 222, 322, 9); p_fill(radial(125, 175, 210, a, b));
    Bmp *in = bmp_new(g_to->w, g_to->h);
    Saved sv = begin(in, g_m.a);
    for (float x = -340; x < 260; x += 17) {
        draw_line(x, 14, x + 322, 336, 1.3f, alpha(line, 0.55f));
        draw_line(x + 322, 14, x, 336, 1.3f, alpha(line, 0.55f));
    }
    for (int j = 0; j < 20; j++) for (int i = 0; i < 14; i++) {
        p_ellipse(9 + (float)i * 17, 6 + (float)j * 17, 1.9f, 1.9f); p_fill(solid(alpha(line, 0.8f)));
    }
    end(sv);
    int x0 = (int)(24 * g_m.a), x1 = (int)(226 * g_m.a), y0 = (int)(24 * g_m.a), y1 = (int)(326 * g_m.a);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        uint32_t c = in->px[y * in->w + x], *d = &g_to->px[y * g_to->w + x];
        uint32_t k = 256 - (c >> 24);
        *d = c + (((*d & 0xff00ff) * k >> 8 & 0xff00ff) | ((*d >> 8 & 0xff00ff) * k & 0xff00ff00));
    }
    bmp_free(in);
    p_rrect(24, 24, 202, 302, 4); p_stroke(2.2f, solid(line));
    p_ellipse(125, 175, 50, 66); p_fill_stroke(solid(b), 3, solid(line));
    p_ellipse(125, 175, 42, 58); p_stroke(1.2f, solid(line));
    static const float at[4][2] = {{125, 143}, {101, 175}, {149, 175}, {125, 207}};
    for (int i = 0; i < 4; i++) draw_suit((int[]){SPADES, HEARTS, DIAMONDS, CLUBS}[i], at[i][0], at[i][1], 27, line);
}

static const Bmp *card_sprite(Card c, int px)
{
    Slot *s = slot(KEY(K_CARD, c, px));
    if (s->b) return s->b;
    float k = (float)px / 350;
    Bmp *b = bmp_new((int)(250 * k + 0.5f) + 2, px + 2);
    Saved sv = begin(b, k);
    g_m.e = g_m.f = 1;
    p_rrect(0, 0, 250, 350, 17); p_fill(linear(0, 0, 0xffffffff, 60, 350, 0xfff4f1e9));
    g_m.e = g_m.f = 0;
    if (c == NOCARD) card_back(); else card_front(c);
    p_rrect(1, 1, 248, 348, 16); p_stroke(1.6f, solid(0x60000000));
    end(sv);
    s = slot(KEY(K_CARD, c, px));
    s->b = b;
    return b;
}

void draw_shadow(float x, float y, float w, float h, float r, float blur, float al)
{
    float k = m_unit();
    int pw = (int)(w * k), ph = (int)(h * k), pb = (int)(blur * k / 2) + 1;
    uint64_t key = (uint64_t)K_SHADOW << 56 | (uint64_t)pw << 36 | (uint64_t)ph << 16 | (uint64_t)pb << 8 | (uint64_t)(int)r;
    Slot *s = slot(key);
    if (!s->b) {
        Bmp *b = bmp_new(pw + pb * 6, ph + pb * 6);
        Saved sv = begin(b, 1);
        p_rrect((float)pb * 3, (float)pb * 3, (float)pw, (float)ph, r * k); p_fill(solid(0xff000000));
        end(sv);
        bmp_blur(b, pb);
        s->b = b;
    }
    blit(s->b, x, y, 0, 1, 1, al);
}

void draw_card(Card c, float x, float y, float h, float rot, float flip, float al)
{
    int px = (int)(h * m_unit() + 0.5f);
    const Bmp *b = card_sprite(c, px);
    if (fabsf(rot) < 0.15f) {
        draw_shadow(x + 2, y + 4, h * CARD_RATIO * (flip < 0.3f ? 0.3f : flip), h, 6, 7, 0.42f * al);
        b = card_sprite(c, px);
    }
    blit(b, x, y, rot, flip, 1, al);
}

/* ---- chips ------------------------------------------------------------- */

static const struct { int64_t v; Color c, spot; const char *name; } chip[] = {
    {2500000, 0xff2f8f94, 0xfff5e7b8, "25K"}, {500000, 0xffa8552a, 0xfff3e3c2, "5K"}, {100000, 0xffe0a92a, 0xff30323a, "1K"},
    {50000, 0xff6b2f94, 0xfff2e8ff, "500"}, {10000, 0xff25272d, 0xfff0f0f0, "100"}, {2500, 0xff1d7a45, 0xfff2f5ee, "25"},
    {500, 0xffb8202c, 0xfff7efe9, "5"}, {100, 0xffe9e7e1, 0xff3d6fb3, "1"}, {50, 0xff9aa3ad, 0xffe6ebf0, "\xc2\xbd"}};
#define NCHIP (int)(sizeof chip / sizeof *chip)
#define SQUASH 0.64f

static const Bmp *chip_sprite(int i, int px)          /* px: diameter */
{
    Slot *s = slot(KEY(K_CHIP, i, px));
    if (s->b) return s->b;
    float k = (float)px / 100;
    Bmp *b = bmp_new(px + 4, (int)(k * (100 * SQUASH + 16)) + 4);
    Saved sv = begin(b, k);
    m_translate(2, 2);
    float ry = 49 * SQUASH, cy = ry;
    Color dark = mix(chip[i].c, 0xff000000, 0.45f);
    p_move(1, cy); p_line(1, cy + 13); p_cubic(1, cy + 13 + ry * 0.55f, 24, cy + 13 + ry, 50, cy + 13 + ry);
    p_cubic(76, cy + 13 + ry, 99, cy + 13 + ry * 0.55f, 99, cy + 13); p_line(99, cy); p_close();
    p_fill(linear(0, 0, dark, 50, 0, mix(chip[i].c, 0xff000000, 0.12f)));
    for (int j = 0; j < 5; j++) {     /* edge inserts on the side */
        float t = PI * (0.1f + 0.2f * (float)j), u = t + 0.16f;
        float q[] = {50 + 49 * cosf(t), cy + ry * sinf(t), 50 + 49 * cosf(u), cy + ry * sinf(u),
            50 + 49 * cosf(u), cy + 13 + ry * sinf(u), 50 + 49 * cosf(t), cy + 13 + ry * sinf(t)};
        p_poly(q, 4); p_fill(solid(mix(chip[i].spot, 0xff000000, 0.15f)));
    }
    m_translate(50, cy); m_scale(1, SQUASH);
    p_ellipse(0, 0, 49, 49); p_fill(linear(-40, -40, mix(chip[i].c, 0xffffffff, 0.16f), 40, 40, chip[i].c));
    for (int j = 0; j < 10; j++) {
        float t = PI * 0.2f * (float)j + 0.31f, w = 0.13f;
        float q[] = {49 * cosf(t), 49 * sinf(t), 49 * cosf(t + w), 49 * sinf(t + w), 49 * cosf(t + 2 * w), 49 * sinf(t + 2 * w),
            36 * cosf(t + 2 * w), 36 * sinf(t + 2 * w), 36 * cosf(t), 36 * sinf(t)};
        p_poly(q, 5); p_fill(solid(chip[i].spot));
    }
    p_ring(0, 0, 49, 2); p_fill(solid(0x50000000));
    p_ring(0, 0, 35, 2.5f); p_fill(solid(alpha(chip[i].spot, 0.8f)));
    p_ellipse(0, 0, 28, 28); p_fill(solid(mix(chip[i].c, 0xffffffff, 0.85f)));
    p_text(F_CARD, strlen(chip[i].name) > 2 ? 25 : 34, 0, strlen(chip[i].name) > 2 ? 9 : 12, CENTER, chip[i].name);
    p_fill(solid(0xff24262c));
    end(sv);
    s->b = b;
    return b;
}
void draw_chip(int64_t v, float x, float y, float size)
{
    for (int i = 0; i < NCHIP; i++) if (chip[i].v == v) { blit(chip_sprite(i, (int)(size * m_unit())), x, y, 0, 1, 1, 1); return; }
}

void draw_chips(int64_t amt, float x, float y, float size)
{
    int n[NCHIP] = {0}, cols = 0, total = 0;
    for (int i = 0; i < NCHIP; i++) { n[i] = (int)(amt / chip[i].v > 40 ? 40 : amt / chip[i].v); amt %= chip[i].v; total += n[i]; }
    for (int i = 0; i + 1 < NCHIP - 1 && total < 6; i++) while (n[i] && total < 6) {  /* a bet is rarely one chip */
        n[i]--; n[i + 1] += (int)(chip[i].v / chip[i + 1].v); total += (int)(chip[i].v / chip[i + 1].v) - 1;
    }
    for (int i = 0; i < NCHIP; i++) if (n[i]) cols += (n[i] + 11) / 12;
    float step = size * 0.93f, cx = x - step * (float)(cols - 1) / 2, k = m_unit();
    int px = (int)(size * k), rise = (int)(size * k * 0.13f + 0.5f);
    for (int i = 0; i < NCHIP; i++) while (n[i] > 0) {
        int m = n[i] > 12 ? 12 : n[i];
        n[i] -= m;
        draw_shadow(cx + size * 0.12f, y + size * 0.16f, size, size * 0.7f, size * 0.3f, 6, 0.4f);
        const Bmp *b = chip_sprite(i, px);
        int bx = (int)(g_m.a * cx + g_m.e) - b->w / 2, by = (int)(g_m.d * y + g_m.f) - b->h / 2;
        for (int j = 0; j < m; j++) blit_at(b, bx + (j * 7 % 3 - 1) * (px > 26), by - j * rise, 1);
        cx += step;
    }
}

void draw_dealer_button(float x, float y)
{
    int px = (int)(40 * m_unit());
    Slot *s = slot(KEY(K_BUTTON, 0, px));
    if (!s->b) {
        Bmp *b = bmp_new(px + 4, px + 4);
        Saved sv = begin(b, (float)px / 100);
        m_translate(3, 3);
        p_ellipse(50, 56, 47, 40); p_fill(solid(0xff8d8a80));
        p_ellipse(50, 48, 47, 41); p_fill(linear(20, 10, 0xffffffff, 80, 90, 0xffdedace));
        p_text(F_UIB, 21, 50, 55, CENTER, "DEALER"); p_fill(solid(0xff202226));
        end(sv);
        s->b = b;
    }
    draw_shadow(x + 1, y + 4, 38, 34, 17, 5, 0.45f);
    blit(slot(KEY(K_BUTTON, 0, px))->b, x, y, 0, 1, 1, 1);
}

void draw_shoe(float x, float y, float full)
{
    draw_shadow(x, y + 6, 150, 100, 10, 14, 0.6f);
    fill_rrect(x - 75, y - 52, 150, 104, 9, linear(0, y - 52, 0xff34363e, 0, y + 52, 0xff15161a));
    fill_rrect(x - 66, y - 43, 132, 78, 5, solid(0xff0b0c0e));
    int n = 4 + (int)(full * 34);
    for (int i = 0; i < n; i++)
        fill_rrect(x + 58 - (float)i * 3.1f, y - 40, 2.2f, 72, 0.8f, solid(i % 3 ? 0xffe9e4d8 : 0xffbdb6a6));
    fill_rrect(x - 62, y - 40, 8, 72, 2, solid(0x40ffffff));
    p_rrect(x - 75, y - 52, 150, 104, 9); p_stroke(1.3f, solid(0x50ffffff));
}
void draw_discards(float x, float y, float full)
{
    draw_shadow(x, y + 5, 86, 112, 8, 12, 0.5f);
    fill_rrect(x - 43, y - 56, 86, 112, 8, linear(0, y - 56, 0x90a32632, 0, y + 56, 0xb05c1119));
    int n = (int)(full * 14 + 0.99f);
    for (int i = 0; i < n; i++) draw_card(NOCARD, x + 1, y + 6 - (float)i * 1.2f, 92, 0, 1, 1);
    p_rrect(x - 43, y - 56, 86, 112, 8); p_stroke(1.5f, solid(0x70ff9a9a));
}

/* ---- portraits --------------------------------------------------------- */

static void face(const Look *l, int mood, bool blink) /* 100 x 100 */
{
    Color sh = mix(l->skin, 0xff5a2a18, 0.28f), ln = mix(l->skin, 0xff2a120a, 0.62f), hr = l->hair_c, hd = mix(hr, 0xff000000, 0.35f);
    float w = 17.5f + l->jaw * 5;
    p_rrect(0, 0, 100, 100, 0); p_fill(radial(50, 34, 74, mix(l->back, 0xffffffff, 0.16f), mix(l->back, 0xff000000, 0.55f)));
    if (l->hair == 2 || l->hair == 6) {               /* hair behind */
        float b = l->hair == 2 ? 88 : 68;
        p_move(50, 14); p_cubic(20, 14, 24, 48, 22, b); p_quad(50, b + 6, 78, b); p_cubic(76, 48, 80, 14, 50, 14); p_close();
        p_fill(linear(0, 20, hr, 0, b, hd));
    }
    if (l->hair == 3) { p_ellipse(50, 13, 11, 10); p_fill(solid(hd)); }
    if (l->hair == 4) for (int i = 0; i < 11; i++) {
        float t = PI + PI * (float)i / 10; p_ellipse(50 + 23 * cosf(t), 38 + 23 * sinf(t), 8.5f, 8.5f); p_fill(solid(i & 1 ? hr : hd));
    }
    /* shoulders and neck */
    p_move(38, 76); p_cubic(20, 80, 8, 84, 4, 104); p_line(96, 104); p_cubic(92, 84, 80, 80, 62, 76); p_close();
    p_fill(linear(10, 80, mix(l->shirt, 0xffffffff, 0.12f), 90, 100, mix(l->shirt, 0xff000000, 0.3f)));
    p_move(41, 60); p_line(59, 60); p_line(61, 78); p_quad(50, 88, 39, 78); p_close(); p_fill(linear(0, 64, sh, 0, 84, l->skin));
    p_move(38, 76); p_line(50, 90); p_line(44, 96); p_line(33, 79); p_close(); p_move(62, 76); p_line(50, 90); p_line(56, 96); p_line(67, 79); p_close();
    p_fill(solid(mix(l->shirt, 0xffffffff, 0.3f)));
    /* ears and head */
    p_ellipse(50 - w - 0.5f, 47, 3.6f, 5.6f); p_ellipse(50 + w + 0.5f, 47, 3.6f, 5.6f); p_fill(solid(sh));
    p_move(50 - w, 38); p_cubic(50 - w, 58, 50 - w + 3 - l->jaw * 2, 66, 43 - l->jaw * 3, 71); p_quad(50, 76, 57 + l->jaw * 3, 71);
    p_cubic(50 + w - 3 + l->jaw * 2, 66, 50 + w, 58, 50 + w, 38); p_cubic(50 + w, 16, 50 - w, 16, 50 - w, 38); p_close();
    p_fill(radial(46, 38, 44, mix(l->skin, 0xffffffff, 0.12f), sh));
    p_ellipse(39, 56, 5, 3.6f); p_ellipse(61, 56, 5, 3.6f); p_fill(solid(0x24d04030));
    if (l->beard == 1 || l->beard == 3) {
        Color c = l->beard == 1 ? alpha(hr, 0.33f) : hr;
        p_move(50 - w, 48); p_cubic(50 - w, 64, 40, 62, 42, 58.5f); p_quad(50, 55.5f, 58, 58.5f); p_cubic(60, 62, 50 + w, 64, 50 + w, 48);
        p_cubic(50 + w + 1, 66, 62, 80, 50, l->beard == 3 ? 82 : 76); p_cubic(38, l->beard == 3 ? 80 : 76, 49 - w, 66, 50 - w, 48); p_close();
        p_fill(solid(c));
    }
    if (l->beard == 4) { p_move(43, 66); p_quad(50, 63, 57, 66); p_quad(56, 78, 50, 79); p_quad(44, 78, 43, 66); p_close(); p_fill(solid(hr)); }
    /* mouth */
    float my = 64;
    if (mood == MOOD_HAPPY) {
        p_move(42, my - 1.5f); p_quad(50, my + 0.5f, 58, my - 1.5f); p_quad(50, my + 9, 42, my - 1.5f); p_close(); p_fill(solid(0xff7a2320));
        p_move(43.5f, my - 0.9f); p_quad(50, my + 0.9f, 56.5f, my - 0.9f); p_quad(50, my + 4, 43.5f, my - 0.9f); p_close(); p_fill(solid(0xfff8f4ec));
    } else {
        float c = mood == MOOD_GRIM ? -3.2f : 1.6f;
        p_move(43, my - c * 0.3f); p_quad(50, my + c, 57, my - c * 0.3f); p_stroke(1.9f, solid(mix(ln, 0xffa03028, 0.5f)));
    }
    if (l->beard == 2 || l->beard == 3 || l->beard == 4) {
        p_move(50, 57.5f); p_cubic(44, 56.5f, 41, 60, 38.5f, 63.5f); p_quad(45, 63.5f, 50, 61); p_quad(55, 63.5f, 61.5f, 63.5f); p_cubic(59, 60, 56, 56.5f, 50, 57.5f); p_close();
        p_fill(solid(l->beard == 3 ? hd : hr));
    }
    /* nose */
    p_move(50.5f, 44); p_cubic(51, 50, 55, 54, 52.5f, 56); p_quad(50, 57.3f, 47, 56); p_stroke(1.3f, solid(alpha(ln, 0.75f)));
    /* eyes and brows */
    for (int s = -1; s <= 1; s += 2) {
        float x = 50 + (float)s * 8.7f, by = 38.5f, tilt = mood == MOOD_GRIM ? 2.0f : mood == MOOD_HAPPY ? -0.6f : 0.4f;
        p_move(x - (float)s * 5, by + tilt); p_quad(x, by - 2.2f, x + (float)s * 5.5f, by + 0.6f); p_stroke(2.1f, solid(l->hair ? hd : ln));
        if (l->glasses == 2) continue;
        if (blink) { p_move(x - 4.3f, 45.6f); p_quad(x, 47.4f, x + 4.3f, 45.6f); p_stroke(1.3f, solid(ln)); continue; }
        p_move(x - 4.6f, 45.5f); p_quad(x, 41.2f, x + 4.6f, 45.5f); p_quad(x, 48.6f, x - 4.6f, 45.5f); p_close(); p_fill(solid(0xfffbf8f2));
        p_ellipse(x, 45, 2.3f, 2.4f); p_fill(solid(0xff3a261a));
        p_ellipse(x + 0.7f, 44.2f, 0.7f, 0.7f); p_fill(solid(0xffffffff));
        p_move(x - 4.8f, 45.4f); p_quad(x, 41, x + 4.8f, 45.4f); p_stroke(1.2f, solid(ln));
    }
    if (l->age) {
        for (int s = -1; s <= 1; s += 2) {
            float f = (float)s;
            p_move(50 + f * 7.5f, 56); p_quad(50 + f * 11, 59, 50 + f * 10.5f, 63); p_stroke(0.9f, solid(alpha(ln, 0.5f)));
            p_move(50 + f * 5, 49); p_quad(50 + f * 9, 51, 50 + f * 13, 48.6f); p_stroke(0.8f, solid(alpha(ln, 0.4f)));
        }
        p_move(42, 31); p_quad(50, 29.6f, 58, 31); p_stroke(0.8f, solid(alpha(ln, 0.4f)));
    }
    /* hair in front */
    if (l->hair && l->hat != 3) {
        switch (l->hair) {
        case 1: case 3:
            p_move(50 - w - 1.5f, 43); p_cubic(50 - w - 4, 12, 50 + w + 4, 12, 50 + w + 1.5f, 43); p_quad(50 + w - 2, 30, 60, 27); p_quad(50, 25, 40, 27); p_quad(50 - w + 2, 30, 50 - w - 1.5f, 43); p_close(); break;
        case 4:
            p_move(50 - w - 2, 42); p_cubic(50 - w - 6, 12, 50 + w + 6, 12, 50 + w + 2, 42); p_quad(50 + w - 3, 28, 56, 28); p_quad(50, 32, 44, 28); p_quad(50 - w + 3, 28, 50 - w - 2, 42); p_close(); break;
        case 5:
            p_move(50 - w - 1.5f, 42); p_cubic(50 - w - 6, 10, 62, 6, 50 + w + 2, 24); p_quad(50 + w + 3, 34, 50 + w + 1, 42); p_quad(50 + w - 2, 30, 58, 25); p_quad(44, 32, 50 - w + 3, 28); p_quad(50 - w, 34, 50 - w - 1.5f, 42); p_close(); break;
        default:
            p_move(50 - w - 3, 52); p_cubic(50 - w - 8, 8, 50 + w + 8, 8, 50 + w + 3, 52); p_quad(50 + w - 1, 32, 54, 23); p_quad(44, 34, 50 - w - 0.5f, 38); p_quad(50 - w - 1, 46, 50 - w - 3, 52); p_close(); break;
        }
        p_fill(linear(36, 12, mix(hr, 0xffffffff, 0.14f), 62, 44, hd));
    }
    if (l->glasses) {
        Color f = l->glasses == 2 ? 0xff101114 : l->glasses == 1 ? 0xffb58a3c : 0xff24262b;
        for (int s = -1; s <= 1; s += 2) {
            float x = 50 + (float)s * 8.9f;
            if (l->glasses == 1) p_ellipse(x, 45.5f, 7, 7); else p_rrect(x - 7.6f, 40, 15.2f, 11, l->glasses == 2 ? 5 : 2.5f);
            if (l->glasses == 2) p_fill_stroke(linear(x - 6, 40, 0xff4a4f5a, x + 4, 51, 0xff090a0c), 1.2f, solid(f));
            else p_fill_stroke(solid(0x22ffffff), 1.4f, solid(f));
            draw_line(50 + (float)s * 16.3f, 44, 50 + (float)s * (w + 1), 43, 1.3f, f);
        }
        draw_line(48.2f, 44, 51.8f, 44, 1.5f, f);
    }
    Color hc = l->shirt;
    switch (l->hat) {
    case 1:
        p_move(28, 31); p_cubic(27, 6, 73, 6, 72, 31); p_quad(50, 24, 28, 31); p_close(); p_fill(linear(30, 8, mix(hc, 0xffffffff, 0.2f), 70, 30, hc));
        p_move(27, 31); p_quad(50, 22, 73, 31); p_quad(66, 37.5f, 50, 35); p_quad(34, 37.5f, 27, 31); p_close(); p_fill(solid(mix(hc, 0xff000000, 0.45f))); break;
    case 2:
        p_move(32, 26); p_cubic(33, 2, 44, 3, 50, 7); p_cubic(56, 3, 67, 2, 68, 26); p_close(); p_fill(linear(32, 0, 0xffb08a5c, 68, 26, 0xff6e4d2c));
        p_move(8, 23); p_quad(28, 26, 50, 25); p_quad(72, 26, 92, 23); p_quad(76, 38, 50, 33); p_quad(24, 38, 8, 23); p_close(); p_fill(linear(8, 22, 0xffa17a4c, 90, 36, 0xff5e4024));
        fill_rrect(32, 21, 36, 5, 1, solid(0xff3a2413)); break;
    case 3:
        p_move(50, 9); p_cubic(16, 9, 22, 50, 27, 84); p_quad(38, 90, 44, 84); p_cubic(28, 66, 26, 34, 42, 27); p_quad(50, 24, 58, 27); p_cubic(74, 34, 72, 66, 56, 84); p_quad(62, 90, 73, 84); p_cubic(78, 50, 84, 9, 50, 9); p_close();
        p_fill(linear(20, 10, mix(hc, 0xffffffff, 0.22f), 80, 84, mix(hc, 0xff000000, 0.2f)));
        p_move(38, 76); p_quad(50, 86, 62, 76); p_line(70, 88); p_quad(50, 100, 30, 88); p_close(); p_fill(solid(hc)); break;
    case 4:
        p_move(27, 32); p_quad(50, 22, 73, 32); p_line(73, 27); p_quad(50, 17, 27, 27); p_close(); p_fill(solid(0xff1a1c20));
        p_move(27, 32); p_quad(50, 22, 73, 32); p_quad(64, 42, 50, 38.5f); p_quad(36, 42, 27, 32); p_close(); p_fill(solid(0xa02c8c4c)); break;
    case 5:
        p_move(26, 31); p_cubic(20, 14, 44, 8, 60, 11); p_cubic(76, 12, 80, 26, 74, 31); p_quad(50, 23, 26, 31); p_close(); p_fill(linear(26, 10, 0xff787468, 74, 30, 0xff47443c));
        p_move(30, 30); p_quad(50, 24, 70, 30); p_quad(60, 36, 50, 34.5f); p_quad(40, 36, 30, 30); p_close(); p_fill(solid(0xff34322c)); break;
    default: break;
    }
}

void draw_face(const Look *l, int id, int mood, bool blink, float x, float y, float r, float al)
{
    int px = (int)(r * 2 * m_unit());
    uint64_t key = KEY(K_FACE, id * 8 + mood * 2 + blink, px);
    Slot *s = slot(key);
    if (!s->b) {
        Bmp *b = bmp_new(px, px), *mask = bmp_new(px, px);
        Saved sv = begin(mask, (float)px / 100);
        p_ellipse(50, 50, 47, 47); p_fill(solid(0xff000000));
        g_to = b;
        face(l, mood, blink);
        for (int i = 0; i < px * px; i++) {
            uint32_t a = mask->px[i] >> 24, c = b->px[i], k = a + (a >> 7);
            b->px[i] = ((c & 0xff00ff) * k >> 8 & 0xff00ff) | ((c >> 8 & 0xff00ff) * k & 0xff00ff00);
        }
        p_ring(50, 50, 49.5f, 5); p_fill(linear(15, 5, 0xfff2d58c, 85, 95, 0xff7c5a22));
        p_ring(50, 50, 45, 1); p_fill(solid(0x80000000));
        end(sv);
        bmp_free(mask);
        s->b = b;
    }
    blit(s->b, x, y, 0, 1, 1, al);
}

/* ---- backgrounds ------------------------------------------------------- */

static float hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
static float noise(float x, float y)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hash2(xi, yi), b = hash2(xi + 1, yi), c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
typedef struct { float r, g, b; } V3;
static uint32_t pack(V3 c)
{
    int r = (int)c.r, g = (int)c.g, b = (int)c.b;
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xff000000u | (uint32_t)(r << 16 | g << 8 | b);
}
static V3 lerp3(V3 a, V3 b, float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return (V3){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static V3 scale3(V3 a, float k) { return (V3){a.r * k, a.g * k, a.b * k}; }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

static float table_poker(float x, float y)            /* distance to the table edge, negative inside */
{
    float qx = fabsf(x - 800) - 330, qy = fabsf(y - 385);
    if (qx < 0) qx = 0;
    return hypotf(qx, qy) - 300;
}
static float table_bj(float x, float y)
{
    const float rx = 765, ry = 712;
    float px = (x - 800) / rx, py = (y - 50) / ry, k0 = hypotf(px, py), k1 = hypotf(px / rx, py / ry);
    float d = k1 > 1e-9f ? k0 * (k0 - 1) / k1 : -ry, t = 34 - y;
    return d > t ? d : t;
}

static V3 wood(float u, float v)      /* u along the grain */
{
    float g = noise(u * 0.012f, v * 0.35f) * 0.55f + noise(u * 0.05f, v * 1.3f) * 0.3f + noise(u * 0.3f, v * 2.5f) * 0.15f;
    float ring = 0.5f + 0.5f * sinf((v * 0.22f + g * 7));
    return lerp3((V3){46, 22, 11}, (V3){112, 60, 30}, g * 0.75f + ring * 0.25f);
}
static V3 room(float x, float y)      /* patterned casino carpet in low light */
{
    float u = fmodf(x + y + 4000, 92) - 46, v = fmodf(x - y + 4000, 92) - 46;
    float d = fabsf(fabsf(u) - 40), e = fabsf(fabsf(v) - 40);
    V3 c = {38, 14, 18};
    if (d < 1.6f || e < 1.6f) c = (V3){74, 50, 26};
    float r = hypotf(u, v);
    if (r < 11 && r > 7) c = (V3){78, 54, 28};
    if (r < 4) c = (V3){92, 34, 34};
    c = scale3(c, 0.82f + 0.36f * noise(x * 1.4f, y * 1.4f));
    float l = 1.05f - hypotf((x - 800) / 1150, (y - 430) / 680);
    return scale3(c, l < 0.12f ? 0.12f : l);
}

static void paint_table(Bmp *b, float (*dist)(float, float), bool line)
{
    Mat m = g_m;
    const float rail = 46;
    for (int j = 0; j < b->h; j++) for (int i = 0; i < b->w; i++) {
        float x = ((float)i + 0.5f - m.e) / m.a, y = ((float)j + 0.5f - m.f) / m.d, d = dist(x, y);
        V3 c;
        float px = 1 / m.a;
        if (d > px) {
            c = room(x, y);
            float s = dist(x, y - 16);
            c = scale3(c, 0.35f + 0.65f * smooth(0, 60, s));
        } else if (d > -rail) {
            float t = -d / rail;      /* 0 outer edge .. 1 inner edge */
            float ex = dist(x + 1, y) - d, ey = dist(x, y + 1) - d;
            float u = fabsf(atan2f(y - 385, x - 800)) * 700;
            c = wood(u, t * rail);
            float bulge = (t - 0.5f) * 2, lit = -(ex * -0.35f + ey * -0.9f) * -bulge;
            float shade = 0.75f + 0.35f * lit + 0.35f * (1 - bulge * bulge);
            c = scale3(c, shade);
            float spec = smooth(0.75f, 1.0f, 1 - fabsf(t - (0.42f + 0.12f * ey)) * 3.2f);
            c = lerp3(c, (V3){255, 226, 184}, spec * 0.20f);
            if (t > 0.90f) {          /* brass strip */
                float q = (t - 0.90f) / 0.10f;
                c = lerp3((V3){238, 200, 118}, (V3){112, 78, 28}, q + 0.25f * noise(u * 0.05f, 3));
            }
            if (d > -px) c = lerp3(c, scale3(room(x, y), 0.35f), 1 + d / px);
        } else {
            float in = -d - rail;
            float l = 1.18f - 0.62f * hypotf((x - 800) / 720, (y - 330) / 420);
            c = scale3((V3){17, 104, 62}, l);
            float n = noise(x * 1.9f, y * 1.9f) * 0.6f + hash2(i, j) * 0.4f;
            c = scale3(c, 0.88f + 0.22f * n);
            c = scale3(c, 0.95f + 0.1f * noise(x * 0.02f, y * 0.02f));
            c = scale3(c, 0.45f + 0.55f * smooth(0, 34, in + 8 * smooth(200, 560, y)));
            if (line) {
                float q = fabsf(in - 92);
                c = lerp3(c, (V3){214, 190, 120}, (1 - smooth(1.1f, 1.1f + 1.5f * px, q)) * 0.55f);
            }
        }
        b->px[j * b->w + i] = pack(c);
    }
}

void bg_poker(Bmp *b)
{
    paint_table(b, table_poker, true);
    g_to = b;
    Paint ink = solid(0x40f0d890);
    p_text(F_SERIFB, 40, 800, 268, CENTER, "CARDEM"); p_fill(ink);
    for (int i = 0; i < 5; i++) {     /* places for the board */
        p_rrect(800 + ((float)i - 2) * 103 - 48, 350 - 67, 96, 134, 8); p_stroke(1.4f, solid(0x38f0d890));
    }
}

void bg_blackjack(Bmp *b, const char *limits)
{
    paint_table(b, table_bj, false);
    g_to = b;
    Color gold = 0xb8ecd08a;
    text_arc(F_SERIFB, 37, 800, 0, 420, 322, PI / 2, true, 3, solid(gold), "BLACKJACK PAYS 3 TO 2");
    text_arc(F_SERIF, 19, 800, 0, 440, 356, PI / 2, true, 1.5f, solid(alpha(gold, 0.6f)), "Dealer must stand on all 17s");
    for (int k = 0; k < 2; k++) {     /* insurance line */
        float r = k ? 412.0f : 376.0f;
        for (int i = 0; i <= 60; i++) {
            float t = PI * (0.17f + 0.66f * (float)i / 60), x = 800 + (r + 85) * cosf(t), y = r * sinf(t);
            if (i) p_line(x, y); else p_move(x, y);
        }
        p_stroke(1.8f, solid(alpha(gold, 0.55f)));
    }
    text_arc(F_UIB, 20, 800, 0, 485, 400, PI / 2, true, 4, solid(alpha(gold, 0.75f)), "INSURANCE PAYS 2 TO 1");
    /* the dealer's chip tray */
    fill_rrect(610, 44, 380, 54, 8, linear(0, 44, 0xff101114, 0, 98, 0xff2c2e34));
    static const Color row[] = {0xffe9e7e1, 0xffb8202c, 0xffb8202c, 0xff1d7a45, 0xff1d7a45, 0xff25272d, 0xff25272d, 0xff6b2f94, 0xffe0a92a};
    for (int i = 0; i < 9; i++) for (int j = 0; j < 9; j++) {
        float x = 620 + (float)i * 40.5f, y = 50 + (float)j * 4.7f;
        fill_rrect(x, y, 36, 4.1f, 1.5f, linear(x, 0, mix(row[i], 0xff000000, 0.45f), x + 18, 0, row[i]));
        fill_rrect(x + 14, y, 7, 4.1f, 0, solid(0xb0ffffff));
    }
    fill_rrect(496, 48, 92, 62, 5, linear(0, 48, 0xff1b1c20, 0, 110, 0xff0d0e10));
    p_rrect(496, 48, 92, 62, 5); p_stroke(1.5f, solid(0xffb9954a));
    text(F_UI, 12, 542, 67, CENTER, 0xffd9c48c, "TABLE LIMITS");
    text(F_UIB, 17, 542, 93, CENTER, 0xffffffff, limits);
}

void bg_lobby(Bmp *b)
{
    Mat m = g_m;
    for (int j = 0; j < b->h; j++) for (int i = 0; i < b->w; i++) {
        float x = ((float)i + 0.5f - m.e) / m.a, y = ((float)j + 0.5f - m.f) / m.d;
        float l = 1.25f - 0.85f * hypotf((x - 800) / 1000, (y - 300) / 640);
        V3 c = scale3((V3){14, 84, 51}, l < 0.16f ? 0.16f : l);
        c = scale3(c, 0.86f + 0.24f * (noise(x * 1.9f, y * 1.9f) * 0.6f + hash2(i, j) * 0.4f));
        float e = (float)(j < b->h - 1 - j ? j : b->h - 1 - j) / m.d;
        if (e < 26) {
            c = scale3(wood(x, e), 0.7f + 0.9f * (1 - fabsf(e - 12) / 13));
            if (e > 23) c = (V3){206, 166, 88};
        } else c = scale3(c, 0.5f + 0.5f * smooth(26, 60, e));
        b->px[j * b->w + i] = pack(c);
    }
    g_to = b;
}
