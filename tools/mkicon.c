/* Draws the app icon and writes it as an .ico file. */
#include <stdio.h>
#include "../src/art.h"
static void put(FILE *f, uint32_t v, int n) { while (n--) { fputc((int)(v & 255), f); v >>= 8; } }
int main(int argc, char **argv)
{
    static const int size[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    enum { N = sizeof size / sizeof *size };
    FILE *f = argc > 1 ? fopen(argv[1], "wb") : NULL;
    if (!f) return 1;
    put(f, 0, 2); put(f, 1, 2); put(f, N, 2);
    uint32_t at = 6 + 16 * N;
    for (int i = 0; i < N; i++) {
        uint32_t s = (uint32_t)size[i], bytes = 40 + s * s * 4 + (s + 31) / 32 * 4 * s;
        put(f, s & 255, 1); put(f, s & 255, 1); put(f, 0, 2); put(f, 1, 2); put(f, 32, 2); put(f, bytes, 4); put(f, at, 4);
        at += bytes;
    }
    for (int i = 0; i < N; i++) {
        int s = size[i];
        Bmp *b = bmp_new(s, s);
        g_to = b;
        float k = (float)s / 100;
        g_m = (Mat){k, 0, 0, k, 0, 0};
        p_rrect(2, 2, 96, 96, 21); p_fill(linear(20, 0, 0xffffe09a, 80, 100, 0xff94691f));
        p_rrect(7, 7, 86, 86, 17); p_fill(radial(50, 36, 70, 0xff1f9a5c, 0xff07341f));
        Mat m = g_m;
        for (int c = 0; c < 2; c++) {
            m_translate(c ? 60 : 38, c ? 53 : 51); m_rotate(c ? 0.2f : -0.24f);
            p_rrect(-21, -30, 42, 60, 5); p_fill_stroke(solid(0xfffdfbf5), 1.4f, solid(0x90000000));
            draw_suit(c ? SPADES : HEARTS, c ? 0 : -3, 0, c ? 35 : 30, c ? 0xff15161a : 0xffc8142c);
            g_m = m;
        }
        put(f, 40, 4); put(f, (uint32_t)s, 4); put(f, (uint32_t)s * 2, 4); put(f, 1, 2); put(f, 32, 2);
        for (int j = 0; j < 6; j++) put(f, 0, 4);
        for (int y = s - 1; y >= 0; y--) for (int x = 0; x < s; x++) {
            uint32_t c = b->px[y * s + x], a = c >> 24;
            for (int j = 0; j < 3; j++) { uint32_t v = c >> (j * 8) & 255; if (a) { v = v * 255 / a; if (v > 255) v = 255; } put(f, v, 1); }
            put(f, a, 1);
        }
        for (int j = 0; j < (s + 31) / 32 * 4 * s; j++) fputc(0, f);
        bmp_free(b);
    }
    return fclose(f) != 0;
}
