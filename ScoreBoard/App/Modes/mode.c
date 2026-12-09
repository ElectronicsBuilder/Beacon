/*
 * mode.c - mode registry and switching.
 */
#include "mode.h"
#include "settings.h"
#include "matrix.h"
#include "usb_keyboard.h"
#include "log.h"
#include "ui_time_edit.h"
#include "ui_text_edit.h"
#include "ui_menu.h"
#include "display_test.h"
#include "scenes.h"
#include "pic_store.h"
#include "countdown.h"
#include "keys.h"
#include "status_led.h"
#include <string.h>

/* Append new games/screens at the end (the saved mode is the index). */
static const AppMode *const modes[] = {
  &mode_pingpong,
  &mode_clock,
  &mode_countdown,
  &mode_countup,
  &mode_messages,
  &mode_show,
};
#define MODE_COUNT ((int)(sizeof modes / sizeof modes[0]))

static int current = -1;

int Mode_Count(void)              { return MODE_COUNT; }
int Mode_CurrentIndex(void)       { return current; }
const AppMode *Mode_Current(void) { return current >= 0 ? modes[current] : NULL; }

const AppMode *Mode_Get(int index)
{
  return (index >= 0 && index < MODE_COUNT) ? modes[index] : NULL;
}

int Mode_Find(const char *name)
{
  for (int i = 0; i < MODE_COUNT; i++)
  {
    if (strcmp(modes[i]->name, name) == 0) return i;
  }
  return -1;
}

static void P_Enter(int index)
{
  if (current >= 0)
  {
    modes[current]->exit();
  }
  current = index;
  calculateClearImage();
  CHANGE_FONT(BLUE);
  modes[current]->enter();
  LOG_I("Mode: %s", modes[current]->name);
}

void Mode_Init(void)
{
  int saved = Settings_GetMode();
  P_Enter((saved >= 0 && saved < MODE_COUNT) ? saved : 0);
}

int Mode_Select(int index)
{
  if (index < 0 || index >= MODE_COUNT)
  {
    return -1;
  }
  if (index != current)
  {
    P_Enter(index);
    Settings_SetMode((uint8_t)index);
  }
  return 0;
}

static int preview_scene;          /* SceneId being previewed, 0 = none */
static uint32_t preview_ms;        /* time left, 0 = until stopped */

static void P_PreviewStart(int scene)
{
  const TimerConfig *t = Timer_Config();
  calculateClearImage();
  Scene_Start((SceneId)scene, t->cd_end[0] ? t->cd_end : t->cd_label);
  preview_scene = scene;
}

int Mode_PreviewScene(int scene, uint32_t seconds)
{
  if (scene <= SCENE_NONE || scene >= SCENE_COUNT) return -1;
  if (DisplayTest_Active()) DisplayTest_Stop();
  if (Menu_Active()) return -1;
  if (preview_scene == 0 && current >= 0) modes[current]->exit();
  P_PreviewStart(scene);
  preview_ms = seconds * 1000u;
  LOG_I("Scene preview: %s", EndPlan_SceneName((SceneId)scene));
  return 0;
}

void Mode_StopPreview(void)
{
  if (preview_scene == 0) return;
  preview_scene = 0;
  calculateClearImage();
  CHANGE_FONT(BLUE);
  if (current >= 0) modes[current]->enter();
}

int Mode_PreviewingScene(void) { return preview_scene > 0 ? preview_scene : 0; }

/* a picture preview uses the same state with preview_scene = -1 */
int Mode_PreviewPicture(int id, uint32_t seconds)
{
  if (Pic_Get(id) == NULL || Menu_Active()) return -1;
  if (DisplayTest_Active()) DisplayTest_Stop();
  if (preview_scene == 0 && current >= 0) modes[current]->exit();
  calculateClearImage();
  Pic_Draw(id, 0, HEIGHT);
  preview_scene = -1;
  preview_ms = seconds * 1000u;
  return 0;
}

void Mode_StartTest(void)
{
  if (DisplayTest_Active()) return;
  if (current >= 0) modes[current]->exit();
  DisplayTest_Start();
}

void Mode_Tick(void)
{
  if (preview_scene != 0)
  {
    if (preview_scene > 0) Scene_Tick();
    if (preview_ms != 0u && --preview_ms == 0u) Mode_StopPreview();
    return;
  }
  if (DisplayTest_Active())
  {
    if (DisplayTest_Tick() && current >= 0)     /* finished: the mode draws its screen again */
    {
      calculateClearImage();
      CHANGE_FONT(BLUE);
      modes[current]->enter();
    }
    return;
  }
  if (Menu_Active())
  {
    Menu_Tick();
    return;
  }
  if (current >= 0)
  {
    modes[current]->tick();
  }
}

void Mode_Key(uint8_t key)
{
  if (key == 0)
  {
    return;
  }
  Led_Flash(LED_ORANGE, 60);
  if (preview_scene != 0)                        /* scene preview: Left/Right other scene */
  {
    if (preview_scene > 0 && (key == KB_LEFT || key == KB_RIGHT))
    {
      int s = preview_scene;
      do s = (s + (key == KB_RIGHT ? 1 : SCENE_COUNT - 1)) % SCENE_COUNT; while (s == SCENE_NONE);
      P_PreviewStart(s);
    }
    else
    {
      Mode_StopPreview();
    }
    return;
  }
  if (DisplayTest_Active())                      /* any key stops the display test */
  {
    DisplayTest_Stop();
    if (current >= 0)
    {
      CHANGE_FONT(BLUE);
      modes[current]->enter();
    }
    return;
  }
  if (Menu_Active())                             /* settings menu (F12) has the keys */
  {
    if (Menu_Key(key) && current >= 0)
    {
      calculateClearImage();                     /* closed: the mode draws its screen again */
      CHANGE_FONT(BLUE);
      modes[current]->enter();
    }
    return;
  }
  if (key == KB_F11 && !TimeEdit_Active() && !TextEdit_Active())   /* full display test */
  {
    Mode_StartTest();
    return;
  }
  if (key == KB_F12 && !TimeEdit_Active() && !TextEdit_Active())
  {
    if (current >= 0) modes[current]->exit();
    Menu_Open();
    return;
  }
  if (key >= KB_F1 && key <= KB_F8)
  {
    Mode_Select(key - KB_F1);
    return;
  }
  if (TimeEdit_Active() || TextEdit_Active())   /* typing: + - = _ are text, not brightness */
  {
    if (current >= 0) modes[current]->key(key);
    return;
  }
  if (key == '+' || key == '=')
  {
    Matrix_SetBrightness(Matrix_GetBrightness() + MATRIX_BRIGHTNESS_STEP);
    Settings_BrightnessChanged();
    return;
  }
  if (key == '-' || key == '_')
  {
    uint8_t b = Matrix_GetBrightness();
    Matrix_SetBrightness(b > MATRIX_BRIGHTNESS_STEP ? b - MATRIX_BRIGHTNESS_STEP : MATRIX_BRIGHTNESS_MIN);
    Settings_BrightnessChanged();
    return;
  }
  if (current >= 0)
  {
    modes[current]->key(key);
  }
}
