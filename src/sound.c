#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include "sound.h"

#define SR 44100
#define FRAMES 882                    /* 20 ms */
#define NBUF 4
#define VARIANTS 4
#define VOICES 24
#define ROOM (SR * 24)

bool snd_muted;
typedef struct { float *s; int n; } Clip;
typedef struct { const Clip *c; int pos; float l, r; } Voice;
static Clip clips[S_COUNT][VARIANTS];
static float *room;
static Voice voices[VOICES];
static CRITICAL_SECTION lock;
static HWAVEOUT dev;
static HANDLE wake, thread;
static WAVEHDR hdr[NBUF];
static short pcm[NBUF][FRAMES * 2];
static volatile LONG running;
static bool ready;
static volatile float vol_fx = 0.8f, vol_room = 0.4f;
static float room_now;

static uint32_t seed = 12345;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 8388608.0f - 1; }
static float rnd01(void) { return rnd() * 0.5f + 0.5f; }

typedef struct { float lo, bp, f, q; } Svf;           /* band-pass filter */
static float svf(Svf *v, float x)
{
    float hi = x - v->lo - v->q * v->bp;
    v->bp += v->f * hi; v->lo += v->f * v->bp;
    return v->bp;
}
static Svf band(float hz, float q) { return (Svf){0, 0, 2 * sinf(3.14159265f * hz / SR), q}; }

static Clip make(float sec) { Clip c = {calloc((size_t)(sec * SR), sizeof(float)), (int)(sec * SR)}; return c; }

static void swish(Clip c, float at, float len, float hz0, float hz1, float vol)
{
    Svf f = band(hz0, 0.9f);
    int a = (int)(at * SR), n = (int)(len * SR);
    for (int i = 0; i < n && a + i < c.n; i++) {
        float t = (float)i / (float)n;
        f.f = 2 * sinf(3.14159265f * (hz0 + (hz1 - hz0) * t) / SR);
        float e = sinf(3.14159265f * powf(t, 0.6f));
        c.s[a + i] += svf(&f, rnd()) * e * e * vol;
    }
}
static void tick(Clip c, float at, float hz, float decay, float vol)
{
    Svf f = band(hz, 0.5f);
    int a = (int)(at * SR);
    for (int i = 0; i < SR / 12 && a + i < c.n; i++) c.s[a + i] += svf(&f, rnd()) * expf(-(float)i / (decay * SR)) * vol;
}
static void clink(Clip c, float at, float pitch, float vol)          /* clay chip on clay chip */
{
    static const float hz[6] = {2650, 3870, 5230, 6890, 8420, 11200}, amp[6] = {0.6f, 1, 0.8f, 0.6f, 0.35f, 0.2f};
    int a = (int)(at * SR);
    for (int k = 0; k < 6; k++) {
        float w = 6.2831853f * hz[k] * pitch * (1 + rnd() * 0.012f) / SR, d = 0.011f / (1 + (float)k * 0.35f) * SR, ph = rnd() * 3;
        for (int i = 0; i < SR / 10 && a + i < c.n; i++) c.s[a + i] += sinf(w * (float)i + ph) * expf(-(float)i / d) * amp[k] * vol * 0.4f;
    }
    tick(c, at, 4200 * pitch, 0.0016f, vol * 0.8f);
}
static void thump(Clip c, float at, float hz, float decay, float vol)
{
    int a = (int)(at * SR);
    for (int i = 0; i < SR / 5 && a + i < c.n; i++) {
        float t = (float)i / SR;
        c.s[a + i] += sinf(6.2831853f * hz * t * (1 + 0.4f * expf(-t * 70))) * expf(-t / decay) * vol;
    }
    tick(c, at, 900, 0.004f, vol * 0.5f);
}
static void bell(Clip c, float at, float hz, float vol)
{
    int a = (int)(at * SR);
    for (int i = 0; a + i < c.n; i++) {
        float t = (float)i / SR, e = 1 - expf(-t * 900);
        c.s[a + i] += e * vol * (sinf(6.2831853f * hz * t) * expf(-t * 5) + 0.3f * sinf(6.2831853f * hz * 2.76f * t) * expf(-t * 11));
    }
}

static void build(void)
{
    for (int v = 0; v < VARIANTS; v++) {
        float p = 1 + rnd() * 0.08f;
        Clip c = clips[S_DEAL][v] = make(0.22f);
        swish(c, 0, 0.13f, 2600 * p, 5200 * p, 0.55f); tick(c, 0.125f, 2300 * p, 0.006f, 0.5f);
        c = clips[S_FLIP][v] = make(0.16f);
        tick(c, 0, 3400 * p, 0.004f, 0.6f); swish(c, 0.004f, 0.06f, 4200, 2600, 0.35f); tick(c, 0.055f, 1700 * p, 0.009f, 0.7f);
        c = clips[S_CHIP][v] = make(0.2f);
        clink(c, 0, p, 0.55f); clink(c, 0.045f + rnd01() * 0.02f, p * 1.06f, 0.3f);
        c = clips[S_CHIPS][v] = make(0.5f);
        float t = 0;
        for (int i = 0; i < 7; i++) { clink(c, t, p * (0.94f + rnd01() * 0.16f), 0.5f * (0.5f + rnd01() * 0.5f) * (1 - t)); t += 0.02f + rnd01() * 0.045f; }
        c = clips[S_RAKE][v] = make(0.75f);
        swish(c, 0, 0.55f, 700, 1300, 0.28f); t = 0.05f;
        for (int i = 0; i < 13; i++) { clink(c, t, p * (0.9f + rnd01() * 0.2f), 0.3f * rnd01() + 0.1f); t += 0.015f + rnd01() * 0.055f; }
        c = clips[S_SHUFFLE][v] = make(1.9f);
        for (int k = 0; k < 2; k++) {
            t = (float)k * 0.95f;
            for (int i = 0; i < 46; i++) { tick(c, t, 1900 + rnd01() * 2200, 0.0035f, 0.22f + 0.25f * rnd01()); t += 0.0055f + 0.007f * rnd01(); }
            for (int i = 0; i < 34; i++) { tick(c, t + 0.1f, 2600 + rnd01() * 1500, 0.0025f, 0.24f); t += 0.0058f; }
            thump(c, t + 0.13f, 190, 0.02f, 0.25f);
        }
        c = clips[S_KNOCK][v] = make(0.35f);
        thump(c, 0, 165 * p, 0.028f, 0.6f); thump(c, 0.13f, 158 * p, 0.03f, 0.5f);
        c = clips[S_FOLD][v] = make(0.3f);
        swish(c, 0, 0.2f, 2200 * p, 1500, 0.4f); tick(c, 0.17f, 1500, 0.008f, 0.35f);
        c = clips[S_CLICK][v] = make(0.05f); tick(c, 0, 2600, 0.002f, 0.4f);
        c = clips[S_TURN][v] = make(0.7f); bell(c, 0, 880, 0.16f);
        c = clips[S_WIN][v] = make(1.6f); bell(c, 0, 659.3f, 0.16f); bell(c, 0.12f, 830.6f, 0.15f); bell(c, 0.24f, 987.8f, 0.16f);
    }
    /* Room: a dozen murmuring voices, distant chips, and air */
    float *r = calloc(ROOM + SR, sizeof *r);
    for (int k = 0; r && k < 12; k++) {
        float f0 = 95 + rnd01() * 120, ph = 0, env = 0, goal = 0, a = 0.5f + rnd01() * 0.5f;
        Svf f1 = band(500, 0.25f), f2 = band(1300, 0.25f);
        int next = 0;
        bool talking = false;
        for (int i = 0; i < ROOM + SR; i++) {
            if (i >= next) {
                if (rnd01() < 0.07f) talking = !talking;
                goal = talking && rnd01() < 0.8f ? 0.4f + rnd01() * 0.6f : 0;
                f1.f = 2 * sinf(3.14159265f * (300 + rnd01() * 450) / SR);
                f2.f = 2 * sinf(3.14159265f * (900 + rnd01() * 1000) / SR);
                f0 *= 1 + rnd() * 0.05f;
                if (f0 < 85) f0 = 95;
                if (f0 > 240) f0 = 200;
                next = i + (int)((0.09f + rnd01() * 0.16f) * SR);
            }
            env += (goal - env) * 0.0012f;
            ph += f0 / SR;
            if (ph >= 1) ph -= 1;
            float src = (ph < 0.1f ? 1.0f : -0.11f) + rnd() * 0.06f;
            r[i] += (svf(&f1, src) + 0.45f * svf(&f2, src)) * env * a * 0.035f;
        }
    }
    if (r) {
        Clip c = {r, ROOM + SR};
        for (int i = 0; i < 34; i++) { float t = rnd01() * 24; for (int j = 0; j < 4; j++) clink(c, t + (float)j * 0.04f * (1 + rnd01()), 0.95f + rnd01() * 0.1f, 0.012f * rnd01()); }
        float lp = 0, lp2 = 0;
        for (int i = 0; i < ROOM + SR; i++) {
            lp += (r[i] - lp) * 0.17f;                /* far away means duller */
            lp2 += (rnd() - lp2) * 0.02f;
            r[i] = lp + lp2 * 0.03f;
        }
        for (int i = 0; i < SR; i++) { float t = (float)i / SR; r[i] = r[i] * t + r[ROOM + i] * (1 - t); }
    }
    room = r;
}

static void mix(short *out)
{
    static int rp;
    float buf[FRAMES * 2] = {0};
    float target = vol_room;
    for (int i = 0; i < FRAMES && room; i++) {
        room_now += (target - room_now) * 0.0001f;
        buf[i * 2] = room[rp] * room_now * 2.2f;
        buf[i * 2 + 1] = room[(rp + ROOM / 2) % ROOM] * room_now * 2.2f;
        rp = (rp + 1) % ROOM;
    }
    EnterCriticalSection(&lock);
    for (int v = 0; v < VOICES; v++) if (voices[v].c) {
        Voice *q = &voices[v];
        for (int i = 0; i < FRAMES && q->pos < q->c->n; i++, q->pos++) {
            buf[i * 2] += q->c->s[q->pos] * q->l; buf[i * 2 + 1] += q->c->s[q->pos] * q->r;
        }
        if (q->pos >= q->c->n) q->c = NULL;
    }
    LeaveCriticalSection(&lock);
    for (int i = 0; i < FRAMES * 2; i++) {
        float x = buf[i];
        x = x / (1 + fabsf(x) * 0.35f);
        out[i] = (short)(x > 1 ? 32767 : x < -1 ? -32767 : x * 32767);
    }
}

static DWORD WINAPI run(void *arg)
{
    (void)arg;
    build();
    WAVEFORMATEX f = {WAVE_FORMAT_PCM, 2, SR, SR * 4, 4, 16, 0};
    if (waveOutOpen(&dev, WAVE_MAPPER, &f, (DWORD_PTR)wake, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) return 0;
    for (int i = 0; i < NBUF; i++) {
        hdr[i] = (WAVEHDR){.lpData = (char *)pcm[i], .dwBufferLength = sizeof pcm[i]};
        waveOutPrepareHeader(dev, &hdr[i], sizeof hdr[i]);
        hdr[i].dwFlags |= WHDR_DONE;
    }
    EnterCriticalSection(&lock); ready = true; LeaveCriticalSection(&lock);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    while (running) {
        for (int i = 0; i < NBUF; i++) if (hdr[i].dwFlags & WHDR_DONE) {
            hdr[i].dwFlags &= ~(DWORD)WHDR_DONE;
            mix(pcm[i]);
            if (waveOutWrite(dev, &hdr[i], sizeof hdr[i]) != MMSYSERR_NOERROR) { hdr[i].dwFlags |= WHDR_DONE; Sleep(200); }
        }
        WaitForSingleObject(wake, 100);
    }
    waveOutReset(dev);
    for (int i = 0; i < NBUF; i++) waveOutUnprepareHeader(dev, &hdr[i], sizeof hdr[i]);
    waveOutClose(dev);
    return 0;
}

void snd_init(void)
{
    InitializeCriticalSection(&lock);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    running = 1;
    thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
}
void snd_close(void)
{
    if (!thread) return;
    running = 0;
    SetEvent(wake);
    WaitForSingleObject(thread, 2000);
}
void snd_levels(float fx, float rm) { vol_fx = fx * fx; vol_room = rm * rm; }

void snd_play(Sound s, float vol, float x)
{
    if (!thread || snd_muted) return;
    static int turn;
    float pan = x / 1600;
    pan = pan < 0 ? 0 : pan > 1 ? 1 : pan;
    EnterCriticalSection(&lock);
    if (ready) for (int v = 0; v < VOICES; v++) if (!voices[v].c) {
        float g = vol * vol_fx * 1.3f;
        voices[v] = (Voice){&clips[s][turn++ % VARIANTS], 0, g * (1.15f - 0.5f * pan), g * (0.65f + 0.5f * pan)};
        break;
    }
    LeaveCriticalSection(&lock);
}
