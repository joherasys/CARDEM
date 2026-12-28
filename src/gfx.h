/* Software renderer: anti-aliased paths, sprites and text on a 32-bit bitmap.
   Drawing uses table units (the view is 1600 x 900); a matrix maps them to pixels. */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include <stdbool.h>

typedef struct { int w, h; uint32_t *px; } Bmp;       /* premultiplied ARGB */
typedef struct { float a, b, c, d, e, f; } Mat;       /* x' = ax + cy + e, y' = bx + dy + f */
typedef uint32_t Color;                               /* 0xAARRGGBB, not premultiplied */
typedef struct { int kind; Color c0, c1; float x0, y0, x1, y1; } Paint;

extern Bmp *g_to;                                     /* where drawing goes */
extern Mat g_m;

Bmp *bmp_new(int w, int h);
void bmp_free(Bmp *b);
void bmp_blur(Bmp *b, int radius);

Mat mat_mul(Mat m, Mat n);                            /* n first, then m */
void m_translate(float x, float y);
void m_scale(float x, float y);
void m_rotate(float rad);
float m_unit(void);                                   /* pixels per unit */

Color alpha(Color c, float a);
Color mix(Color a, Color b, float t);
Paint solid(Color c);
Paint linear(float x0, float y0, Color c0, float x1, float y1, Color c1);
Paint radial(float x, float y, float r, Color in, Color out);

void p_move(float x, float y);
void p_line(float x, float y);
void p_quad(float x1, float y1, float x, float y);
void p_cubic(float x1, float y1, float x2, float y2, float x, float y);
void p_close(void);
void p_rrect(float x, float y, float w, float h, float r);
void p_ellipse(float x, float y, float rx, float ry);
void p_ring(float x, float y, float r, float width);
void p_poly(const float *xy, int n);
void p_fill(Paint p);
void p_stroke(float width, Paint p);                  /* strokes and clears the path */
void p_fill_stroke(Paint fill, float width, Paint line);

void fill_rrect(float x, float y, float w, float h, float r, Paint p);
void draw_line(float x0, float y0, float x1, float y1, float w, Color c);
void dim_all(float a);

/* Sprite centred on x,y. 1 sprite pixel = 1 screen pixel when sx = sy = 1. */
void blit(const Bmp *b, float x, float y, float rot, float sx, float sy, float alpha);
void blit_at(const Bmp *b, int x, int y, float alpha); /* pixel position, no scaling */

typedef enum { F_UI, F_UIB, F_SERIF, F_SERIFB, F_CARD, F_COUNT } Font;
enum { LEFT, CENTER, RIGHT };
float text_width(Font f, float size, const char *s);
float text(Font f, float size, float x, float y, int align, Color c, const char *s); /* y = baseline */
float textf(Font f, float size, float x, float y, int align, Color c, const char *fmt, ...);
int text_wrap(Font f, float size, float x, float y, float width, float line, Color c, const char *s);
/* Outlined text that can be rotated: adds glyphs to the current path. */
float p_text(Font f, float size, float x, float y, int align, const char *s);
void text_arc(Font f, float size, float cx, float cy, float rx, float ry, float mid, bool inside,
              float spacing, Paint p, const char *s);
void gfx_text_reset(void);                            /* after a change of scale */
#endif
