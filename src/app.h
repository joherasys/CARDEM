/* The game without a window: feed it time and input, and it draws itself. */
#ifndef APP_H
#define APP_H
#include <wchar.h>
#include "gfx.h"
enum { K_LEFT = 0x25, K_UP, K_RIGHT, K_DOWN, K_SPACE = 0x20, K_ENTER = 0x0D, K_ESC = 0x1B };
void app_init(const wchar_t *save_path);
void app_frame(Bmp *to, double dt);   /* one step of time, then draw */
void app_mouse(int x, int y, bool pressed, bool released);
void app_wheel(int notches);
void app_key(int vk);
bool app_busy(void);                  /* something is moving: draw at full speed */
bool app_ask_close(void);             /* true: safe to close now; false: the game asks first */
bool app_wants_close(void);
bool app_wants_fullscreen(void);      /* reads and clears the request */
void app_save(void);
int app_screen(void);                 /* 0 lobby, 1 poker, 2 blackjack, -1 a dialog is open */
#endif
