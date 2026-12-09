/*
 * show_plan.h - the Show (slideshow / effects playlist): steps and their text
 * form. Pure logic (PC tests); played by Modes/mode_show.c, saved in the
 * EEPROM (record at 0x1800).
 *
 * A step shows something in the top half and in the bottom half of the
 * screen for a number of seconds, then the next step follows (a quick fade
 * or a cut). The list repeats. What a half can show:
 *   normal        the normal screen's lines (clock, countdown or count-up
 *                 layout, with its messages)
 *   scene:<name>  an animation: fireworks stars confetti snow rainbow coderain
 *                 plasma fire warp hearts balloons
 *   pic:<id>      a stored picture (pic list)
 *   off           dark
 *   scene:random  a random scene, picked again each time the step comes
 *   pic:random    a random stored picture
 *   random        a random scene or picture (half the time each)
 * The same scene or full-screen picture on both halves plays over the whole
 * screen; the same random choice on both halves picks once for the whole
 * screen.
 *
 * Text form of a step (console "show add"):
 *   <seconds> <top> <bottom> [clock|countdown|countup] [fade|cut]
 *   e.g.  20 scene:fireworks normal countdown
 */
#ifndef APP_SHOW_PLAN_H
#define APP_SHOW_PLAN_H

#include <stdint.h>
#include <stddef.h>

typedef enum { SHOW_PART_NORMAL, SHOW_PART_SCENE, SHOW_PART_PIC, SHOW_PART_OFF, SHOW_PART_RANDOM,
               SHOW_PART_COUNT } ShowPartKind;   /* new kinds at the end: stored */
#define SHOW_ARG_RANDOM 0u            /* scene / pic with arg 0 = a random one */
typedef enum { SHOW_SCR_CLOCK, SHOW_SCR_COUNTDOWN, SHOW_SCR_COUNTUP, SHOW_SCR_COUNT } ShowScreen;

typedef struct {
  uint8_t kind;                 /* ShowPartKind */
  uint8_t arg;                  /* SceneId or picture id; SHOW_ARG_RANDOM = random */
} ShowPart;

typedef struct {
  ShowPart top, bottom;
  uint8_t  screen;              /* ShowScreen: the "normal" lines */
  uint8_t  fade;                /* 1 = fade into the next step, 0 = cut */
  uint16_t secs;                /* 1..3600 */
} ShowStep;

#define SHOW_STEPS_MAX 24

typedef struct {
  uint8_t  count;
  uint8_t  spare[3];
  ShowStep step[SHOW_STEPS_MAX];
} ShowPlan;

int  ShowPart_Parse(const char *text, ShowPart *p);            /* 0 = ok */
void ShowPart_Format(const ShowPart *p, char *text, size_t len);
const char *ShowScreen_Name(uint8_t screen);
int  ShowScreen_Find(const char *name);                        /* ShowScreen or -1 */

/* argv = seconds top bottom [screen] [fade|cut]; 0 = ok */
int  ShowStep_Parse(int argc, char **argv, ShowStep *s);
void ShowStep_Format(const ShowStep *s, char *text, size_t len);
int  ShowPlan_Valid(const ShowPlan *p);

#endif
