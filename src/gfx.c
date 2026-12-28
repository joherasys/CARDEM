#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include "gfx.h"

Bmp *g_to;
Mat g_m = {1, 0, 0, 1, 0, 0};

static void *need(void *p) { if (!p) { MessageBoxW(NULL, L"Out of memory.", L"CARDEM", MB_ICONERROR); ExitProcess(1); } return p; }

Bmp *bmp_new(int w, int h)
{
    Bmp *b = need(malloc(sizeof *b));
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    b->w = w; b->h = h;
    b->px = need(calloc((size_t)w * (size_t)h, 4));
    return b;
}
void bmp_free(Bmp *b) { if (b) { free(b->px); free(b); } }

void bmp_blur(Bmp *b, int r)          /* three box blurs, close to a gaussian */
{
    if (r < 1) return;
    int n = b->w > b->h ? b->w : b->h;
    uint32_t *tmp = need(malloc((size_t)n * 4));
    for (int pass = 0; pass < 6; pass++) {
        int horiz = pass & 1, len = horiz ? b->w : b->h, lines = horiz ? b->h : b->w, step = horiz ? 1 : b->w;
        for (int l = 0; l < lines; l++) {
            uint32_t *p = b->px + (horiz ? l * b->w : l);
            int s[4] = {0};
            for (int i = 0; i < len; i++) tmp[i] = p[i * step];
#define TAKE(i, op) if ((i) >= 0 && (i) < len) for (int k = 0; k < 4; k++) s[k] op (int)(tmp[i] >> (k * 8) & 255)
            for (int i = 0; i < r; i++) TAKE(i, +=);
            for (int i = 0; i < len; i++) {
                TAKE(i + r, +=);
                TAKE(i - r - 1, -=);
                uint32_t v = 0;
                for (int k = 0; k < 4; k++) v |= (uint32_t)(s[k] / (2 * r + 1)) << (k * 8);
                p[i * step] = v;
            }
        }
    }
    free(tmp);
}

Mat mat_mul(Mat m, Mat n)
{
    return (Mat){m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d, m.b * n.c + m.d * n.d,
        m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f};
}
void m_translate(float x, float y) { g_m = mat_mul(g_m, (Mat){1, 0, 0, 1, x, y}); }
void m_scale(float x, float y) { g_m = mat_mul(g_m, (Mat){x, 0, 0, y, 0, 0}); }
void m_rotate(float r) { float c = cosf(r), s = sinf(r); g_m = mat_mul(g_m, (Mat){c, s, -s, c, 0, 0}); }
float m_unit(void) { return sqrtf(fabsf(g_m.a * g_m.d - g_m.b * g_m.c)); }

Color alpha(Color c, float a)
{
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return (c & 0xffffff) | (Color)((float)(c >> 24) * a + 0.5f) << 24;
}
Color mix(Color a, Color b, float t)
{
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    int k = (int)(t * 256);
    Color r = 0;
    for (int s = 0; s < 32; s += 8) r |= (Color)(((int)(a >> s & 255) * (256 - k) + (int)(b >> s & 255) * k) >> 8) << s;
    return r;
}
Paint solid(Color c) { return (Paint){0, c, c, 0, 0, 0, 0}; }
Paint linear(float x0, float y0, Color c0, float x1, float y1, Color c1) { return (Paint){1, c0, c1, x0, y0, x1, y1}; }
Paint radial(float x, float y, float r, Color in, Color out) { return (Paint){2, in, out, x, y, x + r, y}; }

/* ---- paths ------------------------------------------------------------- */

typedef struct { float x, y; } Pt;
static Pt *pts; static int npts, cap_pts;
static int *subs; static int nsubs, cap_subs;         /* start of each sub-path */
static float cx, cy;                                  /* pen, in user units */

static void add(float x, float y)
{
    if (npts == cap_pts) pts = need(realloc(pts, sizeof *pts * (size_t)(cap_pts = cap_pts * 2 + 256)));
    pts[npts++] = (Pt){g_m.a * x + g_m.c * y + g_m.e, g_m.b * x + g_m.d * y + g_m.f};
    cx = x; cy = y;
}
void p_move(float x, float y)
{
    if (nsubs == cap_subs) subs = need(realloc(subs, sizeof *subs * (size_t)(cap_subs = cap_subs * 2 + 64)));
    subs[nsubs++] = npts;
    add(x, y);
}
void p_line(float x, float y) { add(x, y); }
static int steps_for(float len)
{
    int n = (int)(sqrtf(len * m_unit()) * 1.1f) + 2;
    return n > 64 ? 64 : n;
}
void p_quad(float x1, float y1, float x, float y)
{
    float x0 = cx, y0 = cy;
    int n = steps_for(hypotf(x1 - x0, y1 - y0) + hypotf(x - x1, y - y1));
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (float)n, u = 1 - t;
        add(u * u * x0 + 2 * u * t * x1 + t * t * x, u * u * y0 + 2 * u * t * y1 + t * t * y);
    }
}
void p_cubic(float x1, float y1, float x2, float y2, float x, float y)
{
    float x0 = cx, y0 = cy;
    int n = steps_for(hypotf(x1 - x0, y1 - y0) + hypotf(x2 - x1, y2 - y1) + hypotf(x - x2, y - y2));
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (float)n, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        add(a * x0 + b * x1 + c * x2 + d * x, a * y0 + b * y1 + c * y2 + d * y);
    }
}
void p_close(void)
{
    if (!nsubs || npts == subs[nsubs - 1]) return;
    Pt p = pts[subs[nsubs - 1]];
    Pt q = pts[npts - 1];
    if (p.x != q.x || p.y != q.y) { add(0, 0); pts[npts - 1] = p; }
}
void p_ellipse(float x, float y, float rx, float ry)
{
    const float k = 0.5523f;
    p_move(x + rx, y);
    p_cubic(x + rx, y + ry * k, x + rx * k, y + ry, x, y + ry);
    p_cubic(x - rx * k, y + ry, x - rx, y + ry * k, x - rx, y);
    p_cubic(x - rx, y - ry * k, x - rx * k, y - ry, x, y - ry);
    p_cubic(x + rx * k, y - ry, x + rx, y - ry * k, x + rx, y);
    p_close();
}
void p_ring(float x, float y, float r, float w)
{
    p_ellipse(x, y, r, r);
    Mat m = g_m;
    m_translate(x, y); m_scale(-1, 1);                /* opposite direction cuts a hole */
    p_ellipse(0, 0, r - w, r - w);
    g_m = m;
}
void p_rrect(float x, float y, float w, float h, float r)
{
    const float k = 0.4477f;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    p_move(x + r, y);
    p_line(x + w - r, y); p_cubic(x + w - r * k, y, x + w, y + r * k, x + w, y + r);
    p_line(x + w, y + h - r); p_cubic(x + w, y + h - r * k, x + w - r * k, y + h, x + w - r, y + h);
    p_line(x + r, y + h); p_cubic(x + r * k, y + h, x, y + h - r * k, x, y + h - r);
    p_line(x, y + r); p_cubic(x, y + r * k, x + r * k, y, x + r, y);
    p_close();
}
void p_poly(const float *xy, int n)
{
    p_move(xy[0], xy[1]);
    for (int i = 1; i < n; i++) p_line(xy[i * 2], xy[i * 2 + 1]);
    p_close();
}

/* Signed-area coverage: each edge adds its exact share to the cells it crosses. */
static float *acc; static size_t cap_acc;
static int bx, by, bw, bh, stride;

static void edge(Pt p, Pt q)
{
    float x0 = p.x - (float)bx, y0 = p.y - (float)by, x1 = q.x - (float)bx, y1 = q.y - (float)by, dir = 1;
    if (y0 == y1) return;
    if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    if (y1 <= 0 || y0 >= (float)bh) return;
    float slope = (x1 - x0) / (y1 - y0), x = x0;
    if (y0 < 0) { x -= y0 * slope; y0 = 0; }
    int yend = (int)ceilf(y1);
    if (yend > bh) yend = bh;
    for (int y = (int)y0; y < yend; y++) {
        float *row = acc + (size_t)y * (size_t)stride;
        float lo = y0 > (float)y ? y0 : (float)y, hi = y1 < (float)(y + 1) ? y1 : (float)(y + 1);
        float dy = hi - lo, xn = x + slope * dy, d = dy * dir;
        float a = x < xn ? x : xn, b = x < xn ? xn : x, W = (float)bw;
        x = xn;
        if (a < 0) a = 0;
        if (b < 0) b = 0;
        if (a > W) a = W;
        if (b > W) b = W;
        int i = (int)a, e = (int)ceilf(b);
        if (e <= i + 1) {
            float m = 0.5f * (a + b) - (float)i;
            row[i] += d - d * m; row[i + 1] += d * m;
        } else {
            float s = 1 / (b - a), f = a - (float)i, a0 = 0.5f * s * (1 - f) * (1 - f);
            float g = b - (float)e + 1, am = 0.5f * s * g * g;
            row[i] += d * a0;
            if (e == i + 2) row[i + 1] += d * (1 - a0 - am);
            else {
                float a1 = s * (1.5f - f);
                row[i + 1] += d * (a1 - a0);
                for (int k = i + 2; k < e - 1; k++) row[k] += d * s;
                row[e - 1] += d * (1 - (a1 + (float)(e - i - 3) * s) - am);
            }
            row[e] += d * am;
        }
    }
}

static inline uint32_t mul(uint32_t c, uint32_t a)    /* a: 0..256 */
{
    return ((c & 0xff00ff) * a >> 8 & 0xff00ff) | ((c >> 8 & 0xff00ff) * a & 0xff00ff00);
}
static inline uint32_t premul(Color c)
{
    uint32_t a = c >> 24;
    return mul(c | 0xff000000, a + (a >> 7));
}
static inline uint32_t over(uint32_t d, uint32_t s) { return s + mul(d, 256 - (s >> 24)); }

static void raster(const Pt *v, int n, const int *sub, int ns, Paint p)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        if (v[i].x < x0) x0 = v[i].x;
        if (v[i].x > x1) x1 = v[i].x;
        if (v[i].y < y0) y0 = v[i].y;
        if (v[i].y > y1) y1 = v[i].y;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (float)g_to->w) x1 = (float)g_to->w;
    if (y1 > (float)g_to->h) y1 = (float)g_to->h;
    if (!(x1 > x0 && y1 > y0)) return;
    bx = (int)x0; by = (int)y0;
    bw = (int)ceilf(x1) - bx; bh = (int)ceilf(y1) - by;
    stride = bw + 2;
    size_t size = (size_t)stride * (size_t)bh;
    if (size > cap_acc) { free(acc); acc = need(malloc((cap_acc = size + 4096) * sizeof *acc)); }
    memset(acc, 0, size * sizeof *acc);
    for (int s = 0; s < ns; s++) {
        int a = sub[s], b = s + 1 < ns ? sub[s + 1] : n;
        for (int i = a; i + 1 < b; i++) edge(v[i], v[i + 1]);
        if (b - a > 1) edge(v[b - 1], v[a]);
    }
    uint32_t c = premul(p.c0), lut[257];
    float gx = 0, gy = 0, g0 = 0, rx = 0, ry = 0, rr = 1;
    if (p.kind) {
        for (int i = 0; i <= 256; i++) lut[i] = premul(mix(p.c0, p.c1, (float)i / 256));
        float ax = g_m.a * p.x0 + g_m.c * p.y0 + g_m.e, ay = g_m.b * p.x0 + g_m.d * p.y0 + g_m.f;
        float ux = g_m.a * p.x1 + g_m.c * p.y1 + g_m.e - ax, uy = g_m.b * p.x1 + g_m.d * p.y1 + g_m.f - ay;
        float l2 = ux * ux + uy * uy + 1e-9f;
        gx = ux / l2; gy = uy / l2; g0 = -(ax * gx + ay * gy);
        rx = ax; ry = ay; rr = 256 / sqrtf(l2);
    }
    for (int y = 0; y < bh; y++) {
        float *row = acc + (size_t)y * (size_t)stride, sum = 0;
        uint32_t *d = g_to->px + (size_t)(y + by) * (size_t)g_to->w + bx;
        bool flat = !p.kind;
        if (p.kind == 1 && fabsf(gx) < 1e-7f) {       /* vertical gradient: one color per row */
            float t = (((float)(y + by) + 0.5f) * gy + g0) * 256;
            c = lut[t <= 0 ? 0 : t >= 256 ? 256 : (int)t];
            flat = true;
        }
        for (int x = 0; x < bw; x++) {
            sum += row[x];
            float cov = sum < 0 ? -sum : sum;
            if (cov < 0.004f) continue;
            uint32_t k = cov >= 1 ? 256 : (uint32_t)(cov * 256);
            if (!flat) {
                float fx = (float)(x + bx) + 0.5f, fy = (float)(y + by) + 0.5f, t;
                if (p.kind == 1) t = (fx * gx + fy * gy + g0) * 256;
                else t = sqrtf((fx - rx) * (fx - rx) + (fy - ry) * (fy - ry)) * rr;
                c = lut[t <= 0 ? 0 : t >= 256 ? 256 : (int)t];
            }
            d[x] = over(d[x], k == 256 ? c : mul(c, k));
        }
    }
}

void p_fill(Paint p)
{
    if (npts) raster(pts, npts, subs, nsubs, p);
    npts = nsubs = 0;
}

static void stroke_path(float width, Paint p)
{
    static Pt *out; static int cap_out; static int *os; static int cap_os;
    float r = width * m_unit() / 2;
    int n = 0, ns = 0, k = r < 1.2f ? 6 : r < 4 ? 10 : 18;
    int maxp = npts * (5 + k) + 16;
    if (maxp > cap_out) out = need(realloc(out, sizeof *out * (size_t)(cap_out = maxp)));
    if (npts * 2 + 16 > cap_os) os = need(realloc(os, sizeof *os * (size_t)(cap_os = npts * 2 + 16)));
    for (int s = 0; s < nsubs; s++) {
        int a = subs[s], b = s + 1 < nsubs ? subs[s + 1] : npts;
        for (int i = a; i < b; i++) {
            Pt q = pts[i];
            if (i + 1 < b) {
                Pt w = pts[i + 1];
                float dx = w.x - q.x, dy = w.y - q.y, l = sqrtf(dx * dx + dy * dy);
                if (l > 1e-4f) {
                    dx *= r / l; dy *= r / l;
                    os[ns++] = n;
                    out[n++] = (Pt){q.x + dy, q.y - dx}; out[n++] = (Pt){w.x + dy, w.y - dx};
                    out[n++] = (Pt){w.x - dy, w.y + dx}; out[n++] = (Pt){q.x - dy, q.y + dx};
                }
            }
            if (r > 0.6f) {           /* round joins and ends, same winding as the quads */
                os[ns++] = n;
                for (int j = 0; j < k; j++) {
                    float t = (float)j * 6.2831853f / (float)k;
                    out[n++] = (Pt){q.x + cosf(t) * r, q.y + sinf(t) * r};
                }
            }
        }
    }
    raster(out, n, os, ns, p);
}
void p_stroke(float width, Paint p)
{
    if (npts) stroke_path(width, p);
    npts = nsubs = 0;
}
void p_fill_stroke(Paint f, float width, Paint line)
{
    if (npts) { raster(pts, npts, subs, nsubs, f); stroke_path(width, line); }
    npts = nsubs = 0;
}
void fill_rrect(float x, float y, float w, float h, float r, Paint p) { p_rrect(x, y, w, h, r); p_fill(p); }
void draw_line(float x0, float y0, float x1, float y1, float w, Color c)
{
    p_move(x0, y0); p_line(x1, y1); p_stroke(w, solid(c));
}

/* ---- sprites ----------------------------------------------------------- */

void blit_at(const Bmp *b, int x, int y, float al)
{
    int x0 = x < 0 ? -x : 0, y0 = y < 0 ? -y : 0;
    int x1 = x + b->w > g_to->w ? g_to->w - x : b->w, y1 = y + b->h > g_to->h ? g_to->h - y : b->h;
    uint32_t k = al >= 1 ? 256 : al <= 0 ? 0 : (uint32_t)(al * 256);
    if (!k) return;
    for (int j = y0; j < y1; j++) {
        const uint32_t *s = b->px + (size_t)j * (size_t)b->w;
        uint32_t *d = g_to->px + (size_t)(y + j) * (size_t)g_to->w + x;
        for (int i = x0; i < x1; i++) {
            uint32_t c = s[i];
            if (!(c >> 24)) continue;
            if (k < 256) c = mul(c, k);
            d[i] = c >> 24 == 255 ? c : over(d[i], c);
        }
    }
}

void blit(const Bmp *b, float x, float y, float rot, float sx, float sy, float al)
{
    float px = g_m.a * x + g_m.c * y + g_m.e, py = g_m.b * x + g_m.d * y + g_m.f;
    if (rot == 0 && sx == 1 && sy == 1) {
        blit_at(b, (int)floorf(px - (float)b->w / 2 + 0.5f), (int)floorf(py - (float)b->h / 2 + 0.5f), al);
        return;
    }
    if (fabsf(sx) < 0.01f || fabsf(sy) < 0.01f || al <= 0) return;
    float c = cosf(rot), s = sinf(rot), hw = (float)b->w / 2, hh = (float)b->h / 2;
    float ex = fabsf(c * hw * sx) + fabsf(s * hh * sy), ey = fabsf(s * hw * sx) + fabsf(c * hh * sy);
    int x0 = (int)floorf(px - ex), x1 = (int)ceilf(px + ex), y0 = (int)floorf(py - ey), y1 = (int)ceilf(py + ey);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_to->w) x1 = g_to->w;
    if (y1 > g_to->h) y1 = g_to->h;
    uint32_t k = al >= 1 ? 256 : (uint32_t)(al * 256);
    float ix = c / sx, iy = s / sx, jx = -s / sy, jy = c / sy;        /* inverse mapping */
    for (int j = y0; j < y1; j++) {
        uint32_t *d = g_to->px + (size_t)j * (size_t)g_to->w;
        float dy = (float)j + 0.5f - py;
        for (int i = x0; i < x1; i++) {
            float dx = (float)i + 0.5f - px;
            float u = dx * ix + dy * iy + hw - 0.5f, v = dx * jx + dy * jy + hh - 0.5f;
            if (u <= -1 || v <= -1 || u >= (float)b->w || v >= (float)b->h) continue;
            int ui = (int)floorf(u), vi = (int)floorf(v);
            uint32_t fu = (uint32_t)((u - (float)ui) * 256), fv = (uint32_t)((v - (float)vi) * 256);
            const uint32_t *t = b->px + (ptrdiff_t)vi * b->w + ui;
            bool l = ui >= 0, r = ui + 1 < b->w, up = vi >= 0, dn = vi + 1 < b->h;
            uint32_t a0 = l && up ? t[0] : 0, a1 = r && up ? t[1] : 0;
            uint32_t b0 = l && dn ? t[b->w] : 0, b1 = r && dn ? t[b->w + 1] : 0;
            uint32_t m = mul(mul(a0, 256 - fu) + mul(a1, fu), 256 - fv) + mul(mul(b0, 256 - fu) + mul(b1, fu), fv);
            if (!(m >> 24)) continue;
            if (k < 256) m = mul(m, k);
            d[i] = over(d[i], m);
        }
    }
}

/* ---- text -------------------------------------------------------------- */

static const struct { const wchar_t *face; int weight; } faces[F_COUNT] = {
    {L"Segoe UI", 400}, {L"Segoe UI Semibold", 600}, {L"Georgia", 400}, {L"Georgia", 700}, {L"Cambria", 700}};

typedef struct Glyph { uint32_t key; short w, h, ox, oy; float adv; uint8_t *cov; } Glyph;
#define GMAX 4096
static Glyph glyphs[GMAX]; static int nglyphs;
static HDC tdc;
typedef struct { int key; HFONT f; } FontSlot;
static FontSlot fonts[96]; static int nfonts;

static void use_font(Font f, int px)
{
    if (!tdc) tdc = need(CreateCompatibleDC(NULL));
    int key = (int)f << 16 | px;
    for (int i = 0; i < nfonts; i++) if (fonts[i].key == key) { SelectObject(tdc, fonts[i].f); return; }
    HFONT h = CreateFontW(-px, 0, 0, 0, faces[f].weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, faces[f].face);
    SelectObject(tdc, h);
    if (nfonts < 96) fonts[nfonts++] = (FontSlot){key, h};
}

void gfx_text_reset(void)
{
    for (int i = 0; i < GMAX; i++) free(glyphs[i].cov);
    memset(glyphs, 0, sizeof glyphs);
    nglyphs = 0;
    if (tdc) SelectObject(tdc, GetStockObject(SYSTEM_FONT));
    for (int i = 0; i < nfonts; i++) DeleteObject(fonts[i].f);
    nfonts = 0;
}

static const Glyph *glyph(Font f, int px, unsigned ch)
{
    uint32_t key = (uint32_t)f << 29 | (uint32_t)(px & 0xfff) << 16 | (ch & 0xffff);
    uint32_t i = (key * 2654435761u) >> 20;
    while (glyphs[i].adv != 0) { if (glyphs[i].key == key) return &glyphs[i]; i = (i + 1) % GMAX; }
    if (nglyphs > GMAX * 3 / 4) { gfx_text_reset(); i = (key * 2654435761u) >> 20; }
    nglyphs++;
    Glyph *g = &glyphs[i];
    use_font(f, px);
    GLYPHMETRICS gm = {0};
    MAT2 id = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    DWORD size = GetGlyphOutlineW(tdc, ch, GGO_GRAY8_BITMAP, &gm, 0, NULL, &id);
    g->key = key;
    g->adv = gm.gmCellIncX ? (float)gm.gmCellIncX : 0.01f;
    if (size == GDI_ERROR || !size) return g;
    uint8_t *raw = need(malloc(size));
    GetGlyphOutlineW(tdc, ch, GGO_GRAY8_BITMAP, &gm, size, raw, &id);
    g->w = (short)gm.gmBlackBoxX; g->h = (short)gm.gmBlackBoxY;
    g->ox = (short)gm.gmptGlyphOrigin.x; g->oy = (short)gm.gmptGlyphOrigin.y;
    int pitch = (g->w + 3) & ~3;
    g->cov = need(malloc((size_t)g->w * (size_t)g->h + 1));
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) {
        int v = (int)(y * pitch + x) < (int)size ? raw[y * pitch + x] : 0;
        g->cov[y * g->w + x] = (uint8_t)(v * 255 / 64 > 255 ? 255 : v * 255 / 64);
    }
    free(raw);
    return g;
}

static unsigned next_char(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    if (c >= 0xe0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63u) << 6 | (p[1] & 63u); p += 2; }
    else if (c >= 0xc0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63u); p++; }
    *s = (const char *)p;
    return c;
}

static int font_px(float size) { int p = (int)(size * m_unit() + 0.5f); return p < 7 ? 7 : p > 400 ? 400 : p; }

float text_width(Font f, float size, const char *s)
{
    int px = font_px(size);
    float w = 0;
    while (*s) w += glyph(f, px, next_char(&s))->adv;
    return w / m_unit();
}

float text(Font f, float size, float x, float y, int align, Color c, const char *s)
{
    int px = font_px(size);
    float w = text_width(f, size, s);
    if (align == CENTER) x -= w / 2;
    if (align == RIGHT) x -= w;
    float fx = floorf(g_m.a * x + g_m.e + 0.5f);
    int base = (int)floorf(g_m.d * y + g_m.f + 0.5f);
    uint32_t col = premul(c);
    while (*s) {
        const Glyph *g = glyph(f, px, next_char(&s));
        int gx = (int)fx + g->ox, gy = base - g->oy;
        for (int j = 0; g->cov && j < g->h; j++) {
            if (gy + j < 0 || gy + j >= g_to->h) continue;
            uint32_t *d = g_to->px + (size_t)(gy + j) * (size_t)g_to->w + gx;
            for (int i = 0; i < g->w; i++) {
                uint32_t v = g->cov[j * g->w + i];
                if (!v || gx + i < 0 || gx + i >= g_to->w) continue;
                d[i] = over(d[i], v == 255 ? col : mul(col, v + (v >> 7)));
            }
        }
        fx += g->adv;
    }
    return w;
}

float textf(Font f, float size, float x, float y, int align, Color c, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return text(f, size, x, y, align, c, buf);
}

int text_wrap(Font f, float size, float x, float y, float width, float line, Color c, const char *s)
{
    int lines = 0;
    while (*s) {
        char buf[256]; int n = 0, last = 0;
        const char *p = s, *brk = NULL;
        while (*p && *p != '\n' && n < 250) {
            buf[n++] = *p; buf[n] = 0;
            if (*p == ' ') { last = n - 1; brk = p; }
            p++;
            if (text_width(f, size, buf) > width && brk) { n = last; p = brk + 1; break; }
        }
        buf[n] = 0;
        if (*p == '\n') p++;
        text(f, size, x, y + (float)lines * line, LEFT, c, buf);
        lines++;
        s = p;
    }
    return lines;
}

/* Glyph outlines, for text that is rotated or curved */
#define EM 256
static float glyph_path(Font f, unsigned ch, float k)
{
    use_font(f, EM);
    GLYPHMETRICS gm = {0};
    MAT2 id = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    static uint8_t buf[32768];
    float x0 = cx, y0 = cy;
    DWORD size = GetGlyphOutlineW(tdc, ch, GGO_NATIVE | GGO_UNHINTED, &gm, sizeof buf, buf, &id);
    float adv = (float)gm.gmCellIncX * k;
#define FX(v) ((float)(v).value + (float)(v).fract / 65536.0f)
    if (size != GDI_ERROR) for (uint8_t *p = buf, *end = buf + size; p < end;) {
        TTPOLYGONHEADER *h = (TTPOLYGONHEADER *)p;
        uint8_t *pe = p + h->cb;
        p_move(x0 + FX(h->pfxStart.x) * k, y0 - FX(h->pfxStart.y) * k);
        for (p += sizeof *h; p < pe;) {
            TTPOLYCURVE *c = (TTPOLYCURVE *)p;
#define PX(i) (x0 + FX(c->apfx[i].x) * k)
#define PY(i) (y0 - FX(c->apfx[i].y) * k)
            if (c->wType == TT_PRIM_LINE) for (int i = 0; i < c->cpfx; i++) p_line(PX(i), PY(i));
            else for (int i = 0; i + 1 < c->cpfx; i++) {
                float ex = PX(i + 1), ey = PY(i + 1);
                if (i + 2 < c->cpfx) { ex = (PX(i) + ex) / 2; ey = (PY(i) + ey) / 2; }
                p_quad(PX(i), PY(i), ex, ey);
            }
            p += sizeof *c + (size_t)(c->cpfx - 1) * sizeof c->apfx[0];
        }
        p_close();
    }
    cx = x0; cy = y0;
    return adv;
}
static float glyph_adv(Font f, unsigned ch, float k)
{
    use_font(f, EM);
    GLYPHMETRICS gm = {0};
    MAT2 id = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    GetGlyphOutlineW(tdc, ch, GGO_METRICS | GGO_UNHINTED, &gm, 0, NULL, &id);
    return (float)gm.gmCellIncX * k;
}

float p_text(Font f, float size, float x, float y, int align, const char *s)
{
    float k = size / EM, w = 0;
    for (const char *p = s; *p;) w += glyph_adv(f, next_char(&p), k);
    if (align == CENTER) x -= w / 2;
    if (align == RIGHT) x -= w;
    while (*s) { cx = x; cy = y; x += glyph_path(f, next_char(&s), k); }
    return w;
}

/* Text along an ellipse. mid is the angle of the middle of the text. inside:
   letters stand on the curve with their tops towards the centre. */
void text_arc(Font f, float size, float ox, float oy, float rx, float ry, float mid, bool inside,
              float spacing, Paint p, const char *s)
{
    float k = size / EM, w = 0, dir = inside ? -1.0f : 1.0f;
    for (const char *q = s; *q;) w += glyph_adv(f, next_char(&q), k) + spacing;
    float t = mid, need_len = w / 2;
    while (need_len > 0) { t -= dir * 0.002f; need_len -= 0.002f * hypotf(rx * sinf(t), ry * cosf(t)); }
    while (*s) {
        unsigned ch = next_char(&s);
        float a = glyph_adv(f, ch, k) + spacing, half = a / 2;
        while (half > 0) { t += dir * 0.001f; half -= 0.001f * hypotf(rx * sinf(t), ry * cosf(t)); }
        Mat m = g_m;
        m_translate(ox + rx * cosf(t), oy + ry * sinf(t));
        m_rotate(atan2f(ry * cosf(t) * dir, -rx * sinf(t) * dir));
        cx = -(a - spacing) / 2; cy = 0;
        glyph_path(f, ch, k);
        p_fill(p);
        g_m = m;
        half = a / 2;
        while (half > 0) { t += dir * 0.001f; half -= 0.001f * hypotf(rx * sinf(t), ry * cosf(t)); }
    }
}

void dim_all(float a)                 /* darken the whole target */
{
    uint32_t k = (uint32_t)((1 - a) * 256);
    for (size_t i = 0, n = (size_t)g_to->w * (size_t)g_to->h; i < n; i++) g_to->px[i] = mul(g_to->px[i], k) | 0xff000000;
}
