/*
 * show_plan.c - Show steps and their text form. See show_plan.h.
 */
#include "show_plan.h"
#include "end_plan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const screen_names[SHOW_SCR_COUNT] = { "clock", "countdown", "countup" };

const char *ShowScreen_Name(uint8_t screen)
{
  return screen < SHOW_SCR_COUNT ? screen_names[screen] : "?";
}

int ShowScreen_Find(const char *name)
{
  for (int i = 0; i < SHOW_SCR_COUNT; i++)
  {
    if (strcmp(name, screen_names[i]) == 0) return i;
  }
  return -1;
}

int ShowPart_Parse(const char *text, ShowPart *p)
{
  if (strcmp(text, "normal") == 0) { *p = (ShowPart){ SHOW_PART_NORMAL, 0 }; return 0; }
  if (strcmp(text, "off") == 0)    { *p = (ShowPart){ SHOW_PART_OFF, 0 }; return 0; }
  if (strcmp(text, "random") == 0) { *p = (ShowPart){ SHOW_PART_RANDOM, 0 }; return 0; }
  if (strcmp(text, "scene:random") == 0) { *p = (ShowPart){ SHOW_PART_SCENE, SHOW_ARG_RANDOM }; return 0; }
  if (strcmp(text, "pic:random") == 0)   { *p = (ShowPart){ SHOW_PART_PIC, SHOW_ARG_RANDOM }; return 0; }
  if (strncmp(text, "scene:", 6) == 0)
  {
    int s = EndPlan_SceneFind(text + 6);
    if (s <= SCENE_NONE) return -1;
    *p = (ShowPart){ SHOW_PART_SCENE, (uint8_t)s };
    return 0;
  }
  if (strncmp(text, "pic:", 4) == 0)
  {
    char *end;
    long id = strtol(text + 4, &end, 10);
    if (text[4] == '\0' || *end != '\0' || id < 1 || id > 255) return -1;
    *p = (ShowPart){ SHOW_PART_PIC, (uint8_t)id };
    return 0;
  }
  return -1;
}

void ShowPart_Format(const ShowPart *p, char *text, size_t len)
{
  switch (p->kind)
  {
    case SHOW_PART_NORMAL: snprintf(text, len, "normal"); break;
    case SHOW_PART_SCENE:
      if (p->arg == SHOW_ARG_RANDOM) snprintf(text, len, "scene:random");
      else snprintf(text, len, "scene:%s", EndPlan_SceneName((SceneId)p->arg));
      break;
    case SHOW_PART_PIC:
      if (p->arg == SHOW_ARG_RANDOM) snprintf(text, len, "pic:random");
      else snprintf(text, len, "pic:%u", p->arg);
      break;
    case SHOW_PART_RANDOM: snprintf(text, len, "random"); break;
    default:               snprintf(text, len, "off"); break;
  }
}

int ShowStep_Parse(int argc, char **argv, ShowStep *s)
{
  if (argc < 3 || argc > 5) return -1;
  char *end;
  long secs = strtol(argv[0], &end, 10);
  if (*end == 's') end++;                                 /* "20s" is fine too */
  if (*end != '\0' || secs < 1 || secs > 3600) return -1;
  ShowStep st = { { 0, 0 }, { 0, 0 }, SHOW_SCR_COUNTDOWN, 1, (uint16_t)secs };
  if (ShowPart_Parse(argv[1], &st.top) != 0 || ShowPart_Parse(argv[2], &st.bottom) != 0) return -1;
  for (int i = 3; i < argc; i++)
  {
    int scr = ShowScreen_Find(argv[i]);
    if (scr >= 0) st.screen = (uint8_t)scr;
    else if (strcmp(argv[i], "fade") == 0) st.fade = 1;
    else if (strcmp(argv[i], "cut") == 0) st.fade = 0;
    else return -1;
  }
  *s = st;
  return 0;
}

void ShowStep_Format(const ShowStep *s, char *text, size_t len)
{
  char top[24], bottom[24];
  ShowPart_Format(&s->top, top, sizeof top);
  ShowPart_Format(&s->bottom, bottom, sizeof bottom);
  snprintf(text, len, "%us %s %s %s %s", s->secs, top, bottom, ShowScreen_Name(s->screen), s->fade ? "fade" : "cut");
}

int ShowPlan_Valid(const ShowPlan *p)
{
  if (p->count > SHOW_STEPS_MAX) return 0;
  for (int i = 0; i < p->count; i++)
  {
    const ShowStep *s = &p->step[i];
    if (s->top.kind >= SHOW_PART_COUNT || s->bottom.kind >= SHOW_PART_COUNT) return 0;
    if (s->screen >= SHOW_SCR_COUNT || s->fade > 1u || s->secs < 1u || s->secs > 3600u) return 0;
    if ((s->top.kind == SHOW_PART_SCENE && s->top.arg >= SCENE_COUNT) ||
        (s->bottom.kind == SHOW_PART_SCENE && s->bottom.arg >= SCENE_COUNT)) return 0;
  }
  return 1;
}
