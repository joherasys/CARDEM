/* All sounds are generated at start-up; there are no audio files. */
#ifndef SOUND_H
#define SOUND_H
#include <stdbool.h>
typedef enum { S_DEAL, S_FLIP, S_CHIP, S_CHIPS, S_RAKE, S_SHUFFLE, S_KNOCK, S_FOLD, S_CLICK, S_TURN, S_WIN, S_COUNT } Sound;
void snd_init(void);                  /* without this every call is silent */
void snd_close(void);
void snd_levels(float effects, float room);
void snd_play(Sound s, float volume, float x);        /* x: table position, 0..1600 */
extern bool snd_muted;                /* while fast-forwarding */
#endif
