// The badge's platform layer for doomgeneric (GPL-2.0-or-later), which
// doom/doom.py fetches and builds into the badge firmware. Its other side is
// src/apps/app_doom.h, the app, which declares these doom_badge_* functions.
//
// The engine runs while its caller waits: doom_badge_tick() runs exactly one
// game tic (1/35 s) and draws it. Its clock is the count of those tics, so it
// stands still while another app runs and never makes the engine catch up.
// Input goes straight into the engine's event queue: keys for the buttons and
// one mouse event a tic for the tilt, which Doom turns into analog turning
// and walking. Errors that would end the program (I_Error) return to the
// caller instead, and the engine stays stopped. The link wraps I_Error and
// the screen wipe (doom.py: the melt would block for a second and is lost at
// 64 x 40 anyway).
#include <errno.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d_event.h"
#include "doomgeneric.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "i_video.h"
#include "m_controls.h"
#include "m_menu.h"
#include "r_main.h"

#define ZONE_MB "4"  // Doom's heap in PSRAM: the host run (a demo, E1M1) is the same with 2; room for later maps

extern int messageToPrint, showMessages;  // m_menu.c: a message waits for a key; messages shown

static uint32_t clock_ms;
static jmp_buf on_error;
static int running;
static char error[80];

void DG_Init(void) {}
void DG_DrawFrame(void) {}
void DG_SetWindowTitle(const char *title) { (void)title; }
int DG_GetKey(int *pressed, unsigned char *key) { (void)pressed, (void)key; return 0; }
uint32_t DG_GetTicksMs(void) { return clock_ms; }
void DG_SleepMs(uint32_t ms) { clock_ms += ms; }  // a wait for time to pass: it passes at once

void __wrap_I_Error(char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(error, sizeof error, format, args);
  va_end(args);
  fprintf(stderr, "doom: %s\n", error);
  longjmp(on_error, 1);
}
int __wrap_wipe_StartScreen(int x, int y, int w, int h) { return (void)x, (void)y, (void)w, (void)h, 0; }
int __wrap_wipe_EndScreen(int x, int y, int w, int h) { return (void)x, (void)y, (void)w, (void)h, 0; }
int __wrap_wipe_ScreenWipe(int kind, int x, int y, int w, int h, int tics) {
  return (void)kind, (void)x, (void)y, (void)w, (void)h, (void)tics, 1;
}

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

int badge_sd_mount(void);  // src/main.cpp: the microSD card's FAT at /sd
const char *badge_file_error(void);  // why not

// The engine needs 9.3 kB of stack (on the host), more than the loop task's
// 8 kB, and internal RAM is short. So it runs on a task of its own with 32 kB
// of stack in PSRAM, one job at a time, while the caller waits.
static TaskHandle_t doom_task, caller;
static int (*job)(void), job_result;

static void doom_task_main(void *unused) {
  for ((void)unused;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    job_result = job();
    xTaskNotifyGive(caller);
  }
}

static int run(int (*fn)(void)) {
  if (!doom_task && xTaskCreatePinnedToCoreWithCaps(doom_task_main, "doom", 32768, NULL, uxTaskPriorityGet(NULL), &doom_task,
                                                    xPortGetCoreID(), MALLOC_CAP_SPIRAM) != pdPASS)
    return strcpy(error, "NO MEMORY"), doom_task = NULL, 0;
  caller = xTaskGetCurrentTaskHandle(), job = fn;
  xTaskNotifyGive(doom_task);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  return job_result;
}
#else
static int run(int (*fn)(void)) { return fn(); }
#endif

static char wad[256];

static int start(void) {
  static char *argv[] = {"doom", "-iwad", wad, "-mb", ZONE_MB, NULL};
  if (setjmp(on_error)) return 0;
  doomgeneric_Create(5, argv);
  // The whole picture is the view (no status bar: the app draws health), in
  // low detail (160 columns, plenty for 64), and no messages (unreadable).
  screenblocks = 11, detailLevel = 1, showMessages = 0;
  R_SetViewSize(screenblocks, detailLevel);
  key_nextweapon = ']';
  return running = 1;
}

// Starts the engine on the IWAD at path. 0 if it did not start: doom_badge_error() says why.
int doom_badge_start(const char *path) {
  if (running || error[0]) return running;
#ifdef ESP_PLATFORM
  if (!badge_sd_mount()) return strcpy(error, badge_file_error()), 0;
#endif
  FILE *f = fopen(path, "rb");
  if (!f) return strcpy(error, errno == ENOENT ? "NO WAD" : "BAD CARD"), 0;
  fclose(f);
  void *zone = malloc(atoi(ZONE_MB) << 20);  // the engine would end the program without it
  if (!zone) return strcpy(error, "NO MEMORY"), 0;
  free(zone);
  snprintf(wad, sizeof wad, "%s", path);
  return run(start);
}

static int tick(void) {
  if (setjmp(on_error)) return running = 0;
  doomgeneric_Tick();
  return 1;
}

// One tic with this much turning (right) and walking (forward), in mouse
// steps: 80 turns as fast as the arrow keys, 50 runs. 0 if the engine stopped.
int doom_badge_tick(int turn, int forward) {
  if (!running) return 0;
  if (gamestate == GS_LEVEL && !menuactive && !demoplayback) {
    event_t move = {ev_mouse, 0, turn, forward, 0};
    D_PostEvent(&move);
  }
  clock_ms = ((clock_ms * TICRATE / 1000 + 1) * 1000 + TICRATE - 1) / TICRATE;  // the next tic's first ms
  return run(tick);
}

void doom_badge_key(int down, int key) {
  event_t e = {down ? ev_keydown : ev_keyup, key, down ? key : 0, 0, 0};
  if (running) D_PostEvent(&e);
}

const char *doom_badge_error(void) { return error; }

// What the buttons should mean now: see DOOM_* in src/apps/app_doom.h.
int doom_badge_mode(void) {
  if (!running) return error[0] ? 1 : 0;
  if (messageToPrint) return 2;
  if (menuactive) return 3;
  if (gamestate == GS_INTERMISSION) return 4;
  if (gamestate == GS_LEVEL && !demoplayback) return 5;
  return 6;
}

// The picture, 320 x 200 palette indices, and its palette as red, green, blue.
const unsigned char *doom_badge_screen(unsigned char rgb[768]) {
  for (int i = 0; i < 256; i++) rgb[3 * i] = colors[i].r, rgb[3 * i + 1] = colors[i].g, rgb[3 * i + 2] = colors[i].b;
  return I_VideoBuffer;
}

int doom_badge_health(void) { return players[consoleplayer].health; }

// The level just finished, in percent: kills, items, secrets (100 where there were none).
void doom_badge_tally(int pct[3]) {
  const wbplayerstruct_t *p = &wminfo.plyr[consoleplayer];
  int got[3] = {p->skills, p->sitems, p->ssecret}, of[3] = {wminfo.maxkills, wminfo.maxitems, wminfo.maxsecret};
  for (int i = 0; i < 3; i++) pct[i] = of[i] ? got[i] * 100 / of[i] : 100;
}
