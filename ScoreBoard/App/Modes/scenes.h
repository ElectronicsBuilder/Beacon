/*
 * scenes.h - full-screen animations (fireworks, stars, confetti, snow,
 * rainbow), e.g. when the countdown reaches zero. About 30 frames/s.
 * An optional text is drawn over the animation on the lower text line.
 */
#ifndef APP_SCENES_H
#define APP_SCENES_H

#include "end_plan.h"
#include <stdint.h>

#define TEXT_OVERLAY_MAX 48

void Scene_Start(SceneId id, const char *text);   /* whole screen; clears it */
void Scene_Tick(void);                             /* every 1 ms */

/* Windows: slot 0 or 1, rows y0 .. y0+h-1 (e.g. 0/32 = top half, 32/32 =
 * bottom half). Each slot animates independently; tick both every 1 ms. */
void Scene_StartIn(int slot, SceneId id, int32_t y0, int32_t h, const char *text);
void Scene_TickSlot(int slot);
void Scene_StopSlot(int slot);

#endif
