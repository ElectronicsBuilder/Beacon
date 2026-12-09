/*
 * mode_show.c - Show mode (F6): plays the show steps (show_plan.h) in a loop.
 *
 * A step's halves are drawn by:
 *   normal  the clock / countdown / count-up mode, running underneath with
 *           only the lines of that half (Bands_SetMask)
 *   scene   a scene window (scenes.c, slot 0 = top or whole, slot 1 = bottom)
 *   pic     a stored picture (pic_store.c), drawn once
 *   off     nothing (dark)
 * Keys: Left / Right previous / next step, Space pause / continue.
 */
#include "mode.h"
#include "mode_show.h"
#include "show_plan.h"
#include "pic_store.h"
#include "scenes.h"
#include "ui_bands.h"
#include "ee_record.h"
#include "matrix.h"
#include "layout.h"
#include "FONT.h"
#include "keys.h"
#include "log.h"
#include "cmsis_os.h"
#include "app_hal.h"
#include <string.h>

#define FADE_FRAMES   8u
#define FADE_FRAME_MS 30u

static ShowPlan plan;
static uint8_t running;                 /* Show mode is the active mode */
static int cur;                         /* step playing */
static uint32_t step_start;             /* tick when the step began */
static uint8_t paused;
static uint32_t paused_at;
static const AppMode *normal;           /* mode drawing the "normal" lines, or NULL */
static uint8_t fading;                  /* frames of fade-out left, 0 = none */
static uint32_t fade_next;              /* tick of the next fade frame */
static int pending;                     /* step to start after the fade */
static uint32_t plan_changes;
static uint32_t seen_changes;

/* ------------------------------------------------------------ storage */

void Show_Load(void)
{
  ShowPlan p;
  if (EeRecord_Load(EE_RECORD_SHOW_ADDR, &p, sizeof p) == 0 && ShowPlan_Valid(&p)) plan = p;
}

const ShowPlan *Show_Plan(void) { return &plan; }
int Show_Active(void)           { return running; }
int Show_Step(void)             { return running ? cur + 1 : 0; }
int Show_Paused(void)           { return paused; }

int Show_Set(const ShowPlan *p)
{
  if (!ShowPlan_Valid(p)) return -1;
  plan = *p;
  plan_changes++;
  if (EeRecord_Save(EE_RECORD_SHOW_ADDR, &plan, sizeof plan) != 0)
  {
    LOG_E("Show: EEPROM write failed");
    return -1;
  }
  return 0;
}

/* ------------------------------------------------------------ playing */

static const AppMode *P_ScreenMode(uint8_t screen)
{
  switch (screen)
  {
    case SHOW_SCR_CLOCK:   return &mode_clock;
    case SHOW_SCR_COUNTUP: return &mode_countup;
    default:               return &mode_countdown;
  }
}

static void P_StopParts(void)
{
  if (normal != NULL) normal->exit();
  normal = NULL;
  Scene_StopSlot(0);
  Scene_StopSlot(1);
  Bands_SetMask(BANDS_ALL);
}

static void P_DrawEmpty(void)
{
  calculateClearImage();
  Matrix_SetTextColor(MTX_C_WHITE);
  calculateLEDString("SHOW", LAYOUT_CENTER_X(4, 8), LAYOUT_LINE_Y(1), Font8x8);
  Matrix_SetTextColor(MTX_C_CYAN);
  calculateLEDString("NO STEPS YET", LAYOUT_CENTER_X(12, 8), LAYOUT_LINE_Y(2), Font8x8);
  CHANGE_FONT(BLUE);
}

/* the picture as one full-screen image when both halves show the same tall picture */
/* ------------------------------------------------------------ random parts */

static ShowPart last_pick[2];             /* top, bottom: not the same twice in a row */

static uint32_t P_Rand(uint32_t n)
{
  uint32_t v = 0;
  if (HAL_RNG_GenerateRandomNumber(&hrng, &v) != HAL_OK) v = osKernelGetTickCount() * 2654435761u;
  return n ? v % n : 0u;
}

static ShowPart P_RandomScene(void)
{
  return (ShowPart){ SHOW_PART_SCENE, (uint8_t)(1u + P_Rand(SCENE_COUNT - 1u)) };
}

static ShowPart P_RandomPic(void)
{
  int n = Pic_Count();
  if (n == 0) return P_RandomScene();                     /* no pictures yet: a scene */
  return (ShowPart){ SHOW_PART_PIC, Pic_At((int)P_Rand((uint32_t)n))->id };
}

/* a fixed part for a random one (tries again to avoid repeating the last pick) */
static ShowPart P_Pick(ShowPart p, int half)
{
  int is_random = p.kind == SHOW_PART_RANDOM ||
                  ((p.kind == SHOW_PART_SCENE || p.kind == SHOW_PART_PIC) && p.arg == SHOW_ARG_RANDOM);
  if (!is_random) return p;
  ShowPart r = p;
  for (int tries = 0; tries < 4; tries++)
  {
    if (p.kind == SHOW_PART_SCENE) r = P_RandomScene();
    else if (p.kind == SHOW_PART_PIC) r = P_RandomPic();
    else r = (Pic_Count() > 0 && P_Rand(2) == 0u) ? P_RandomPic() : P_RandomScene();
    if (r.kind != last_pick[half].kind || r.arg != last_pick[half].arg) break;
  }
  last_pick[half] = r;
  return r;
}

/* the step with its random parts chosen; the same random part on both halves is one pick */
static void P_Resolve(const ShowStep *s, ShowStep *r)
{
  *r = *s;
  r->top = P_Pick(s->top, 0);
  if (s->bottom.kind == s->top.kind && s->bottom.arg == s->top.arg) r->bottom = r->top;
  else r->bottom = P_Pick(s->bottom, 1);
}

static int P_FullPic(const ShowStep *s)
{
  const PicInfo *p;
  return s->top.kind == SHOW_PART_PIC && s->bottom.kind == SHOW_PART_PIC && s->top.arg == s->bottom.arg &&
         (p = Pic_Get(s->top.arg)) != NULL && p->h == HEIGHT;
}

static void P_Begin(int index)
{
  P_StopParts();
  cur = index;
  step_start = osKernelGetTickCount();
  if (plan.count == 0)
  {
    P_DrawEmpty();
    return;
  }
  ShowStep resolved;
  P_Resolve(&plan.step[cur], &resolved);
  const ShowStep *s = &resolved;
  const int32_t half = HEIGHT / 2;
  uint8_t mask = (uint8_t)((s->top.kind == SHOW_PART_NORMAL ? BANDS_TOP : 0u) |
                           (s->bottom.kind == SHOW_PART_NORMAL ? BANDS_BOTTOM : 0u));
  calculateClearImage();
  CHANGE_FONT(BLUE);
  if (mask != 0u)
  {
    Bands_SetMask(mask);
    normal = P_ScreenMode(s->screen);
    normal->enter();                                      /* draws only the unmasked lines */
  }
  /* scenes: the same scene on both halves plays over the whole screen */
  if (s->top.kind == SHOW_PART_SCENE && s->bottom.kind == SHOW_PART_SCENE && s->top.arg == s->bottom.arg)
  {
    Scene_StartIn(0, (SceneId)s->top.arg, 0, HEIGHT, "");
  }
  else
  {
    if (s->top.kind == SHOW_PART_SCENE)    Scene_StartIn(0, (SceneId)s->top.arg, 0, half, "");
    if (s->bottom.kind == SHOW_PART_SCENE) Scene_StartIn(1, (SceneId)s->bottom.arg, half, half, "");
  }
  if (P_FullPic(s))
  {
    Pic_Draw(s->top.arg, 0, HEIGHT);
  }
  else
  {
    if (s->top.kind == SHOW_PART_PIC)    Pic_Draw(s->top.arg, 0, half);
    if (s->bottom.kind == SHOW_PART_PIC) Pic_Draw(s->bottom.arg, half, half);
  }
}

/* go to step "index", fading out first if the current step says so */
static void P_Go(int index)
{
  if (plan.count == 0) { P_Begin(0); return; }
  index = (index % plan.count + plan.count) % plan.count;
  if (plan.step[cur < plan.count ? cur : 0].fade)
  {
    pending = index;
    fading = FADE_FRAMES;
    fade_next = osKernelGetTickCount();
  }
  else
  {
    P_Begin(index);
  }
}

static void P_FadeFrame(void)
{
  for (int y = 0; y < HEIGHT; y++)
  {
    for (int x = 0; x < WIDTH; x++)
    {
      struct color *p = &image[y][x];
      p->R = (uint8_t)(p->R * 5u / 8u);
      p->G = (uint8_t)(p->G * 5u / 8u);
      p->B = (uint8_t)(p->B * 5u / 8u);
    }
  }
  matrix_dirty = 1;
}

/* ------------------------------------------------------------ mode */

static void P_Enter(void)
{
  running = 1;
  paused = 0;
  fading = 0;
  seen_changes = plan_changes;
  P_Begin(0);
  LOG_I("Show: %u steps", plan.count);
}

static void P_Exit(void)
{
  P_StopParts();
  running = 0;
}

static void P_Tick(void)
{
  uint32_t now = osKernelGetTickCount();
  if (seen_changes != plan_changes)                       /* plan changed: start again */
  {
    seen_changes = plan_changes;
    fading = 0;
    P_Begin(0);
    return;
  }
  if (fading)
  {
    if ((int32_t)(now - fade_next) >= 0)
    {
      fade_next = now + FADE_FRAME_MS;
      P_FadeFrame();
      if (--fading == 0u) P_Begin(pending);
    }
    return;
  }
  if (normal != NULL) normal->tick();
  Scene_TickSlot(0);
  Scene_TickSlot(1);
  if (plan.count == 0 || paused) return;
  if (now - step_start >= (uint32_t)plan.step[cur].secs * 1000u) P_Go(cur + 1);
}

static void P_Key(uint8_t key)
{
  if (key == KB_RIGHT)      P_Go(cur + 1);
  else if (key == KB_LEFT)  P_Go(cur - 1);
  else if (key == ' ')
  {
    uint32_t now = osKernelGetTickCount();
    if (paused) step_start += now - paused_at;            /* continue where it stopped */
    else paused_at = now;
    paused = (uint8_t)!paused;
  }
}

void Show_Next(int delta)
{
  if (running) P_Go(cur + delta);
}

void Show_Pause(int on)
{
  if (!running || on == (int)paused) return;
  P_Key(' ');
}

const AppMode mode_show = {
  "show", "Show", MODE_KIND_DISPLAY, P_Enter, P_Exit, P_Tick, P_Key
};
