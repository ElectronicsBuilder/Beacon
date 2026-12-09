/*
 * cmd_show.c - console commands for pictures (pic) and the Show mode (show).
 */
#include "commands.h"
#include "cli.h"
#include "log.h"
#include "mode.h"
#include "mode_show.h"
#include "pic_store.h"
#include "show_plan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ pic */

static int P_Hex(const char *s, uint8_t *out, size_t max, size_t *len)
{
  size_t n = strlen(s);
  if (n == 0u || n % 2u != 0u || n / 2u > max) return -1;
  for (size_t i = 0; i < n / 2u; i++)
  {
    unsigned v;
    if (sscanf(s + 2u * i, "%2x", &v) != 1) return -1;
    out[i] = (uint8_t)v;
  }
  *len = n / 2u;
  return 0;
}

static void P_PicList(void)
{
  for (int i = 0; i < Pic_Count(); i++)
  {
    const PicInfo *p = Pic_At(i);
    Cli_Printf("pic=%u size=%ux%u colours=%u name=%s", p->id, p->w, p->h, p->colours, p->name);
  }
  Cli_Printf("pictures=%d slots=%d free=%d", Pic_Count(), Pic_Slots(), Pic_FreeSlots());
}

static int P_Pic(int argc, char **argv)
{
  if (argc >= 2 && strcmp(argv[1], "data") == 0)
  {
    static uint8_t buf[72];
    size_t len;
    char *end;
    long off = strtol(argc >= 3 ? argv[2] : "", &end, 10);
    if (argc != 4 || *end != '\0' || off < 0 || P_Hex(argv[3], buf, sizeof buf, &len) != 0)
      return Cli_Error("pic data <offset> <hex, up to 72 bytes>");
    int rc = Pic_Data((uint32_t)off, buf, len);
    if (rc == -1) return Cli_Error("no upload started (pic new)");
    if (rc != 0) return Cli_Error(rc == -2 ? "past the end of the picture" : "EEPROM write failed");
    return 0;                                     /* quiet: one OK per line */
  }
  if (argc >= 2 && strcmp(argv[1], "new") == 0)
  {
    if (argc != 6) return Cli_Error("pic new <w> <h> <colours> \"name\"");
    int id = Pic_New((uint8_t)atoi(argv[2]), (uint8_t)atoi(argv[3]), (uint16_t)atoi(argv[4]), argv[5]);
    if (id == -3) return Cli_Error("no free space (pic del <id>; a full-screen picture needs 2 slots next to each other)");
    if (id < 0) return Cli_Error(id == -1 ? "size must be 128 x 32 or 128 x 64, 1..256 colours" : "EEPROM write failed");
    Cli_Printf("id=%d", id);
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "end") == 0)
  {
    unsigned crc;
    if (argc != 3 || sscanf(argv[2], "%x", &crc) != 1) return Cli_Error("pic end <crc16 hex>");
    int rc = Pic_End((uint16_t)crc);
    if (rc == -2) return Cli_Error("CRC mismatch: send the picture again");
    if (rc != 0) return Cli_Error(rc == -1 ? "no upload started" : "EEPROM error");
    P_PicList();
    return 0;
  }
  if (argc == 3 && strcmp(argv[1], "del") == 0)
  {
    if (Pic_Delete(atoi(argv[2])) != 0) return Cli_Error("no picture %s", argv[2]);
    LOG_I("Picture %s deleted", argv[2]);
  }
  else if (argc >= 3 && strcmp(argv[1], "show") == 0)
  {
    uint32_t secs = argc >= 4 ? (uint32_t)atoi(argv[3]) : 10u;
    if (Mode_PreviewPicture(atoi(argv[2]), secs) != 0) return Cli_Error("no picture %s (or the F12 menu is open)", argv[2]);
    Cli_Printf("showing=%s", argv[2]);
    return 0;
  }
  else if (argc >= 2)
  {
    return Cli_Error("usage: pic [new|data|end|del <id>|show <id> [s]]");
  }
  P_PicList();
  return 0;
}

/* ------------------------------------------------------------ show */

static void P_ShowList(void)
{
  const ShowPlan *p = Show_Plan();
  char text[96];
  for (int i = 0; i < p->count; i++)
  {
    ShowStep_Format(&p->step[i], text, sizeof text);
    Cli_Printf("step=%d %s", i + 1, text);
  }
  Cli_Printf("steps=%u max=%d playing=%d%s", p->count, SHOW_STEPS_MAX, Show_Step(), Show_Paused() ? " paused" : "");
}

static int P_StepIndex(const char *s, int count)
{
  char *end;
  long n = strtol(s, &end, 10);
  return (*end == '\0' && n >= 1 && n <= count) ? (int)n - 1 : -1;
}

static int P_Show(int argc, char **argv)
{
  ShowPlan p = *Show_Plan();
  int changed = 0;
  if (argc >= 2 && strcmp(argv[1], "add") == 0)
  {
    if (p.count >= SHOW_STEPS_MAX) return Cli_Error("the show is full (%d steps)", SHOW_STEPS_MAX);
    if (ShowStep_Parse(argc - 2, argv + 2, &p.step[p.count]) != 0)
      return Cli_Error("show add <seconds> <top> <bottom> [clock|countdown|countup] [fade|cut]");
    p.count++;
    changed = 1;
  }
  else if (argc >= 3 && strcmp(argv[1], "set") == 0)
  {
    int i = P_StepIndex(argv[2], p.count);
    if (i < 0) return Cli_Error("no step %s", argv[2]);
    if (ShowStep_Parse(argc - 3, argv + 3, &p.step[i]) != 0)
      return Cli_Error("show set <n> <seconds> <top> <bottom> [screen] [fade|cut]");
    changed = 1;
  }
  else if (argc == 3 && strcmp(argv[1], "del") == 0)
  {
    int i = P_StepIndex(argv[2], p.count);
    if (i < 0) return Cli_Error("no step %s", argv[2]);
    memmove(&p.step[i], &p.step[i + 1], (size_t)(p.count - i - 1) * sizeof p.step[0]);
    p.count--;
    changed = 1;
  }
  else if (argc == 4 && strcmp(argv[1], "move") == 0)
  {
    int from = P_StepIndex(argv[2], p.count), to = P_StepIndex(argv[3], p.count);
    if (from < 0 || to < 0) return Cli_Error("show move <n> <to>");
    ShowStep s = p.step[from];
    if (from < to) memmove(&p.step[from], &p.step[from + 1], (size_t)(to - from) * sizeof s);
    else memmove(&p.step[to + 1], &p.step[to], (size_t)(from - to) * sizeof s);
    p.step[to] = s;
    changed = 1;
  }
  else if (argc == 2 && strcmp(argv[1], "clear") == 0)
  {
    p.count = 0;
    changed = 1;
  }
  else if (argc == 2 && strcmp(argv[1], "start") == 0)
  {
    Mode_Select(Mode_Find("show"));
  }
  else if (argc == 2 && (strcmp(argv[1], "next") == 0 || strcmp(argv[1], "prev") == 0))
  {
    Show_Next(strcmp(argv[1], "next") == 0 ? 1 : -1);
  }
  else if (argc == 2 && (strcmp(argv[1], "pause") == 0 || strcmp(argv[1], "play") == 0))
  {
    Show_Pause(strcmp(argv[1], "pause") == 0);
  }
  else if (argc >= 2)
  {
    return Cli_Error("usage: show [add|set|del|move|clear|start|next|prev|pause|play] (help show)");
  }
  if (changed && Show_Set(&p) != 0) return Cli_Error("could not save the show");
  P_ShowList();
  return 0;
}

static const CliCommand show_commands[] = {
  { "show", "[add|set|del|...]", "slideshow: effects, pictures and screens in turns", P_Show,
    "show                       list the steps (the show repeats them in order)\n"
    "show add <s> <top> <bottom> [clock|countdown|countup] [fade|cut]\n"
    "                           add a step: what the top and bottom half show for\n"
    "                           <s> seconds. A half is:\n"
    "                             normal         the normal screen's lines (screen\n"
    "                                            clock / countdown / countup, default\n"
    "                                            countdown) with its messages\n"
    "                             scene:<name>   fireworks stars confetti snow rainbow\n"
    "                                            coderain plasma fire warp hearts balloons\n"
    "                             pic:<id>       a picture (pic)\n"
    "                             off            dark\n"
    "                             scene:random   a random scene (new pick each time)\n"
    "                             pic:random     a random picture\n"
    "                             random         a random scene or picture\n"
    "                           The same scene or full-screen picture on both halves\n"
    "                           fills the whole screen. fade (default) or cut to the next.\n"
    "  e.g. show add 20 scene:fireworks normal\n"
    "       show add 30 normal normal countdown\n"
    "       show add 15 pic:1 pic:1\n"
    "       show add 12 random random       (one random pick, whole screen)\n"
    "show set <n> <s> <top> <bottom> [screen] [fade|cut]   change step n\n"
    "show del <n> | show move <n> <to> | show clear\n"
    "show start                 switch to Show mode (keyboard F6)\n"
    "show next | prev | pause | play\n"
    "Keyboard in Show mode: Left / Right previous / next step, Space pause." },
  { "pic", "[new|data|end|del|show]", "pictures for the show (stored in the EEPROM)", P_Pic,
    "pic                          list: id, size, colours, name; free slots\n"
    "pic show <id> [s]            show it now (10 s; any key stops)\n"
    "pic del <id>                 delete it\n"
    "Pictures are 128x64 (full screen, 2 slots) or 128x32 (half, 1 slot), up to\n"
    "256 colours; 11 slots on a 64 KB EEPROM. Load them with the PC app (Pictures),\n"
    "which uses:\n"
    "pic new <w> <h> <colours> \"name\"   -> id=N\n"
    "pic data <offset> <hex>      palette (colours x RGB) then pixels, <= 72 bytes\n"
    "pic end <crc16>              CRC-16/CCITT of all data; keeps the picture" },
};

void CmdShow_Register(void)
{
  Cli_Register(show_commands, sizeof show_commands / sizeof show_commands[0]);
}
