/*
 * mode_show.h - Show mode: the slideshow / effects playlist (show_plan.h).
 */
#ifndef APP_MODE_SHOW_H
#define APP_MODE_SHOW_H

#include "show_plan.h"

void Show_Load(void);                     /* at boot */
const ShowPlan *Show_Plan(void);
int  Show_Set(const ShowPlan *p);         /* saved; restarts a playing show; 0 = ok */
int  Show_Active(void);                   /* 1 while Show mode is on screen */
int  Show_Step(void);                     /* step playing, 1..; 0 = not playing */
int  Show_Paused(void);
void Show_Next(int delta);                /* +1 next step, -1 previous */
void Show_Pause(int on);

#endif
