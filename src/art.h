/* Everything you see on the table, drawn from code and cached as sprites. */
#ifndef ART_H
#define ART_H
#include "gfx.h"
#include "cards.h"

typedef struct {
    Color skin, hair_c, shirt, back;
    uint8_t hair;                     /* 0 bald 1 short 2 long 3 bun 4 curly 5 swept 6 bob */
    uint8_t beard;                    /* 0 none 1 stubble 2 moustache 3 full 4 goatee */
    uint8_t glasses;                  /* 0 none 1 round 2 shades 3 square */
    uint8_t hat;                      /* 0 none 1 cap 2 cowboy 3 headscarf 4 visor 5 flat cap */
    float jaw;                        /* 0 narrow .. 1 wide */
    uint8_t age;                      /* 1 adds lines */
} Look;
enum { MOOD_CALM, MOOD_HAPPY, MOOD_GRIM };

extern bool art_four_color;
extern int art_back;                  /* 0 red, 1 blue */
void art_reset(void);                 /* after a change of scale or card style */

#define CARD_RATIO (250.0f / 350.0f)
/* flip: 1 flat, 0 edge-on. NOCARD draws the back. */
void draw_card(Card c, float x, float y, float h, float rot, float flip, float al);
void draw_shadow(float x, float y, float w, float h, float r, float blur, float al);
void draw_suit(int suit, float x, float y, float size, Color c);
void draw_chips(int64_t cents, float x, float y, float size);
void draw_chip(int64_t value, float x, float y, float size);
void draw_face(const Look *l, int id, int mood, bool blink, float x, float y, float r, float al);
void draw_dealer_button(float x, float y);
void draw_shoe(float x, float y, float full);
void draw_discards(float x, float y, float full);

void bg_poker(Bmp *b);
void bg_blackjack(Bmp *b, const char *limits);
void bg_lobby(Bmp *b);
#endif
