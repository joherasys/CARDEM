/* Shared by the lobby and the tables. */
#ifndef UI_H
#define UI_H
#include "app.h"
#include "art.h"
#include "cast.h"
#include "sound.h"

typedef struct {
    int64_t bankroll, on_table, peak, big_pot, net_cash, net_tour, net_bj;
    int stakes, hands, hands_won, tours, tour_wins, tour_cashes, bj_hands, bj_won, bj_naturals;
    int vol_fx, vol_room, speed, coach, four_color, back;             /* settings; volumes 0..100 */
    int last_stake, last_buyin, last_tour, last_bj;
} Profile;
extern Profile me;

typedef struct {
    float mx, my;
    bool down, clicked, blocked;      /* blocked: a dialog covers the table */
    int key, wheel;
    double t;                         /* real seconds */
    bool changed;                     /* something was used, so draw again */
    const void *drag;
} Ui;
extern Ui ui;
extern Rng fun;                       /* for looks and chatter only, never for cards */

enum { B_DARK, B_GOLD, B_RED, B_GREEN, B_PLAIN };
bool button(float x, float y, float w, float h, const char *label, int style, int key, bool enabled);
bool hot(float x, float y, float w, float h);
bool slider(const void *id, float x, float y, float w, float *v);     /* v: 0..1 */
void panel(float x, float y, float w, float h, float al);
const char *money(int64_t cents);     /* a few results stay valid at once */
const char *chips_text(int64_t cents, bool dollars);
void plate(float x, float y, float w, const char *name, const char *sub, bool active, float al);
void bubble(float x, float y, const char *s, float al, int side);
void pill(float x, float y, const char *s, Color back, Color ink, float al);
float ease(float t);
float speed_factor(void);

typedef struct {
    bool on, up, gone;                /* gone: hide after arriving */
    Card card;
    float h, x0, y0, r0, x1, y1, r1;
    double t0, t1, flip;              /* flip: when it starts turning over, 0 = no */
} VCard;
void vc_put(VCard *v, Card c, bool up, float x, float y, float rot, float h);
void vc_to(VCard *v, double now, float x, float y, float rot, float delay, float dur);
void vc_draw(VCard *v, double now, float al);
void vc_at(const VCard *v, double now, float *x, float *y);

typedef struct { bool on; int64_t amt; float x0, y0, x1, y1; double t0, t1; int64_t *into; } Fly;
#define NFLY 24
void fly_add(Fly *f, int64_t amt, float x0, float y0, float x1, float y1, double t0, float dur, int64_t *into);
void fly_step(Fly *f, double now);
void fly_draw(const Fly *f, double now, float size);

/* poker.c */
void poker_cash(int64_t sb, int64_t bb, int64_t buyin, int level);
void poker_tour(int64_t buyin, int level);
void poker_update(double dt);
void poker_draw(void);
void poker_background(Bmp *b);
bool poker_busy(void);
bool poker_at_risk(void);             /* leaving now would cost chips */
void poker_leave(void);
/* bjtable.c */
void bjt_open(int64_t min, int64_t max);
void bjt_update(double dt);
void bjt_draw(void);
void bjt_background(Bmp *b);
bool bjt_busy(void);
bool bjt_at_risk(void);
void bjt_leave(void);

void go_lobby(void);
void open_settings(void);
void ask_leave(void);
#endif
