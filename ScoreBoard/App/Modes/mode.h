/*
 * mode.h - display modes (games and other screens) of the scoreboard.
 *
 * Exactly one mode owns the LED matrix at a time. The App task calls
 * Mode_Tick() every millisecond and Mode_Key() for every key from the USB
 * keyboard (and the console "keys" mode outside ping-pong).
 *
 * Keys handled for every mode:  F1..F8 select mode 1..8, '+' / '-' brightness,
 * F12 settings menu (ui_menu.c).
 *
 * Adding a game or screen: write mode_<name>.c with an AppMode, then append
 * it to the table in mode.c (append only: the saved mode is the table index).
 */
#ifndef APP_MODE_H
#define APP_MODE_H

#include <stdint.h>

typedef enum { MODE_KIND_GAME, MODE_KIND_DISPLAY } ModeKind;

typedef struct {
  const char *name;            /* console name, e.g. "pingpong" */
  const char *title;           /* human readable */
  ModeKind kind;
  void (*enter)(void);         /* takes over the matrix (clear and draw) */
  void (*exit)(void);          /* stops its periodic work */
  void (*tick)(void);          /* every 1 ms while active */
  void (*key)(uint8_t key);    /* keyboard key (ASCII or KB_* code) */
} AppMode;

void Mode_Init(void);                      /* enters the saved mode (or the first one) */
int  Mode_Count(void);
const AppMode *Mode_Get(int index);
int  Mode_Find(const char *name);          /* index or -1 */
int  Mode_CurrentIndex(void);
const AppMode *Mode_Current(void);
int  Mode_Select(int index);               /* 0 = ok; switch and save */
void Mode_Tick(void);
void Mode_Key(uint8_t key);
void Mode_StartTest(void);                 /* full display test (display_test.c) */
/* Play a countdown-end scene now, over the current mode, with the countdown's end
 * text on it (to try the effects). seconds 0 = until stopped. Left / Right on the
 * keyboard switch scenes, any other key stops. Returns 0, or -1 for a bad scene. */
int  Mode_PreviewScene(int scene, uint32_t seconds);
void Mode_StopPreview(void);
int  Mode_PreviewingScene(void);           /* SceneId being previewed, 0 = none */
/* Show a stored picture now (whole screen), like a scene preview. */
int  Mode_PreviewPicture(int id, uint32_t seconds);

/* the modes (mode_*.c) */
extern const AppMode mode_pingpong;
extern const AppMode mode_clock;
extern const AppMode mode_countdown;
extern const AppMode mode_countup;
extern const AppMode mode_messages;
extern const AppMode mode_show;

/* 1 while the ping-pong game owns the display (legacy radio/serial input is
 * only used then) */
int PingPong_IsActive(void);

#endif
