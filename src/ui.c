#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ui.h"

Ui ui;
Rng fun;

float ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return 1 - (1 - t) * (1 - t) * (1 - t); }
float speed_factor(void) { return (float[]){0.7f, 1.0f, 1.9f}[me.speed]; }

bool hot(float x, float y, float w, float h)
{
    return !ui.blocked && !ui.drag && ui.mx >= x && ui.my >= y && ui.mx < x + w && ui.my < y + h;
}

bool button(float x, float y, float w, float h, const char *label, int style, int key, bool enabled)
{
    static const Color top[] = {0xff3a3d46, 0xffe6bf62, 0xffb23340, 0xff2f8a55, 0x00000000};
    static const Color bot[] = {0xff1d1f25, 0xffa87a26, 0xff6e1822, 0xff175232, 0x00000000};
    bool over = enabled && hot(x, y, w, h), press = over && ui.down;
    float al = enabled ? 1 : 0.4f, r = h < 40 ? 7 : 10;
    Color a = top[style], b = bot[style];
    if (over) { a = mix(a, 0xffffffff, 0.16f); b = mix(b, 0xffffffff, 0.12f); }
    if (press) { Color t = a; a = b; b = t; y += 1; }
    if (style != B_PLAIN) {
        if (enabled) draw_shadow(x + w / 2, y + h / 2 + 3, w, h, r, 6, 0.45f);
        fill_rrect(x, y, w, h, r, linear(0, y, alpha(a, al), 0, y + h, alpha(b, al)));
        p_rrect(x + 0.7f, y + 0.7f, w - 1.4f, h - 1.4f, r);
        p_stroke(1.3f, solid(alpha(style == B_GOLD ? 0xfffff0c4 : 0xffd9b764, (over ? 0.9f : 0.45f) * al)));
    } else if (over) fill_rrect(x, y, w, h, r, solid(0x28ffffff));
    float size = h * 0.36f;
    if (size > 21) size = 21;
    if (size < 14) size = 14;
    while (size > 9 && text_width(F_UIB, size, label) > w - 10) size -= 0.5f;
    text(F_UIB, size, x + w / 2, y + h / 2 + size * 0.35f, CENTER, alpha(style == B_GOLD ? 0xff241a08 : 0xffffffff, al), label);
    if (!enabled || ui.blocked) return false;
    bool hit = (ui.clicked && over) || (key && ui.key == key);
    if (hit) {
        ui.clicked = false; ui.key = 0; ui.changed = true;
        snd_play(S_CLICK, 0.7f, 800);
    }
    return hit;
}

bool slider(const void *id, float x, float y, float w, float *v)
{
    if (ui.clicked && hot(x - 12, y - 16, w + 24, 32)) { ui.drag = id; ui.clicked = false; }
    bool mine = ui.drag == id, moved = false;
    if (mine) {
        float n = (ui.mx - x) / w;
        n = n < 0 ? 0 : n > 1 ? 1 : n;
        if (n != *v) { *v = n; moved = true; }
        ui.changed = true;
        if (!ui.down) ui.drag = NULL;
    }
    fill_rrect(x, y - 4, w, 8, 4, solid(0xc0101216));
    fill_rrect(x, y - 4, w * *v, 8, 4, linear(x, 0, 0xff8a6420, x + w, 0, 0xfff0cc74));
    float kx = x + w * *v;
    draw_shadow(kx, y + 2, 22, 22, 11, 5, 0.6f);
    p_ellipse(kx, y, 12, 12); p_fill(linear(0, y - 12, 0xfffdeebf, 0, y + 12, 0xffb38432));
    p_ellipse(kx, y, 6, 6); p_fill(solid(mine ? 0xff5a3f10 : 0xff7c5a1e));
    return moved;
}

void panel(float x, float y, float w, float h, float al)
{
    fill_rrect(x, y, w, h, 12, linear(0, y, alpha(0xff1a1d24, al), 0, y + h, alpha(0xff0e1014, al)));
    p_rrect(x + 0.7f, y + 0.7f, w - 1.4f, h - 1.4f, 12); p_stroke(1.3f, solid(alpha(0xffc9a455, 0.55f * al)));
}

static char ring[12][32]; static int ri;
const char *chips_text(int64_t c, bool dollars)
{
    char d[24], *o = ring[ri = (ri + 1) % 12];
    bool neg = c < 0;
    if (neg) c = -c;
    int n = snprintf(d, sizeof d, "%lld", (long long)(c / 100)), k = 0;
    if (neg) o[k++] = '-';
    if (dollars) o[k++] = '$';
    for (int i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) o[k++] = ','; o[k++] = d[i]; }
    o[k] = 0;
    if (c % 100) snprintf(o + k, sizeof ring[0] - (size_t)k, ".%02d", (int)(c % 100));
    return o;
}
const char *money(int64_t c) { return chips_text(c, true); }

void plate(float x, float y, float w, const char *name, const char *sub, bool active, float al)
{
    draw_shadow(x, y + 3, w, 48, 9, 6, 0.5f * al);
    fill_rrect(x - w / 2, y - 24, w, 48, 9, linear(0, y - 24, alpha(active ? 0xff4d3c16 : 0xff282b33, al), 0, y + 24, alpha(active ? 0xff2a200a : 0xff131519, al)));
    p_rrect(x - w / 2 + 0.7f, y - 23.3f, w - 1.4f, 46.6f, 9);
    p_stroke(active ? 2.2f : 1.2f, solid(alpha(active ? 0xffffd873 : 0xffb89550, (active ? 1 : 0.5f) * al)));
    text(F_UI, 16, x, y - 5, CENTER, alpha(0xffe9e2d2, al), name);
    text(F_UIB, 18, x, y + 16, CENTER, alpha(0xfff5d584, al), sub);
}

void bubble(float x, float y, const char *s, float al, int side)      /* side: -1 tail left, 1 tail right, 0 below */
{
    float w = text_width(F_UI, 16, s) + 26, h = 34;
    if (x - w / 2 < 8) x = 8 + w / 2;
    if (x + w / 2 > 1592) x = 1592 - w / 2;
    draw_shadow(x, y + 3, w, h, 12, 6, 0.4f * al);
    p_rrect(x - w / 2, y - h / 2, w, h, 13);
    if (side == 0) { p_move(x - 8, y + h / 2 - 1); p_line(x + 8, y + h / 2 - 1); p_line(x, y + h / 2 + 10); p_close(); }
    else {
        float e = x + (float)side * (w / 2 - 1), o = (float)side * 11;
        p_move(e, y - 7); p_line(e + o, y); p_line(e, y + 7); p_close();
        if (side < 0) { p_move(e, y + 7); p_line(e + o, y); p_line(e, y - 7); p_close(); }
    }
    p_fill(solid(alpha(0xfffbf7ec, 0.96f * al)));
    text(F_UI, 16, x, y + 5.5f, CENTER, alpha(0xff24201a, al), s);
}

void pill(float x, float y, const char *s, Color back, Color ink, float al)
{
    float w = text_width(F_UIB, 15, s) + 20;
    fill_rrect(x - w / 2, y - 13, w, 26, 13, solid(alpha(back, al)));
    p_rrect(x - w / 2 + 0.5f, y - 12.5f, w - 1, 25, 12.5f); p_stroke(1, solid(alpha(0x50ffffff, al)));
    text(F_UIB, 15, x, y + 5.3f, CENTER, alpha(ink, al), s);
}

/* ---- moving cards and chips --------------------------------------------- */

void vc_put(VCard *v, Card c, bool up, float x, float y, float rot, float h)
{
    *v = (VCard){.on = true, .up = up, .card = c, .h = h, .x0 = x, .y0 = y, .r0 = rot, .x1 = x, .y1 = y, .r1 = rot};
}
void vc_at(const VCard *v, double now, float *x, float *y)
{
    float t = now >= v->t1 ? 1 : now <= v->t0 ? 0 : ease((float)((now - v->t0) / (v->t1 - v->t0)));
    *x = v->x0 + (v->x1 - v->x0) * t; *y = v->y0 + (v->y1 - v->y0) * t;
}
void vc_to(VCard *v, double now, float x, float y, float rot, float delay, float dur)
{
    float cx, cy;
    vc_at(v, now, &cx, &cy);
    if (now >= v->t1) v->r0 = v->r1;
    v->x0 = cx; v->y0 = cy;
    v->x1 = x; v->y1 = y; v->r1 = rot;
    v->t0 = now + delay; v->t1 = v->t0 + dur;
}
void vc_draw(VCard *v, double now, float al)
{
    if (!v->on) return;
    if (v->gone && now >= v->t1) { v->on = false; return; }
    if (now < v->t0 && v->t0 - now > 0.001 && v->r0 < -2) return;     /* still in the dealer's hand */
    float x, y, rot = v->r1, flip = 1;
    vc_at(v, now, &x, &y);
    if (now < v->t1) {
        float t = now <= v->t0 ? 0 : ease((float)((now - v->t0) / (v->t1 - v->t0)));
        rot = v->r0 + (v->r1 - v->r0) * t;
    }
    bool up = v->up;
    if (v->flip > 0 && now >= v->flip) {
        float t = (float)(now - v->flip) / 0.26f;
        if (t >= 1) { v->flip = 0; v->up = up = true; }
        else { flip = fabsf(cosf(t * 3.14159f)); up = t > 0.5f; y -= sinf(t * 3.14159f) * 7; }
    }
    draw_card(up ? v->card : NOCARD, x, y, v->h, rot, flip < 0.03f ? 0.03f : flip, al);
}

void fly_add(Fly *f, int64_t amt, float x0, float y0, float x1, float y1, double t0, float dur, int64_t *into)
{
    if (amt <= 0) return;
    for (int i = 0; i < NFLY; i++) if (!f[i].on) {
        f[i] = (Fly){true, amt, x0, y0, x1, y1, t0, t0 + dur, into};
        return;
    }
    if (into) *into += amt;
}
void fly_step(Fly *f, double now)
{
    for (int i = 0; i < NFLY; i++) if (f[i].on && now >= f[i].t1) {
        f[i].on = false;
        if (f[i].into) *f[i].into += f[i].amt;
    }
}
void fly_draw(const Fly *f, double now, float size)
{
    for (int i = 0; i < NFLY; i++) if (f[i].on && now >= f[i].t0) {
        float t = ease((float)((now - f[i].t0) / (f[i].t1 - f[i].t0)));
        draw_chips(f[i].amt, f[i].x0 + (f[i].x1 - f[i].x0) * t, f[i].y0 + (f[i].y1 - f[i].y0) * t, size);
    }
}
