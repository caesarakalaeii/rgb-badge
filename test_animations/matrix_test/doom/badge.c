// Sends every frame Doom draws to the badge as well as to its window.
//
// The build links with -Wl,--wrap=DG_DrawFrame, so the call in doomgeneric's
// i_video.c lands in __wrap_DG_DrawFrame below, and __real_DG_DrawFrame is the
// Xlib backend's own. The badge runs the stream firmware (../src/stream.cpp).
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "doomgeneric.h"

// The badge is 40 x 64 in portrait. Doom's 320 x 200 picture shrinks to
// exactly 64 x 40, so it goes on a quarter turn clockwise: hold the badge with
// its top edge to the left.
#define W 40
#define H 64
#define N (W * H)
#define SCALE (DOOMGENERIC_RESX / H)
_Static_assert(DOOMGENERIC_RESY == W * SCALE, "Doom's buffer must shrink to 64 x 40");

static uint8_t out[6 + N * 3] = {'A', 'd', 'a', (N - 1) >> 8, (N - 1) & 0xff,
                                 ((N - 1) >> 8) ^ ((N - 1) & 0xff) ^ 0x55};
static atomic_bool sending;
static int port = -1;

void __real_DG_DrawFrame(void);

static void *send_frame(void *unused) {
  for (size_t done = 0; done < sizeof out;) {
    ssize_t n = write(port, out + done, sizeof out - done);
    if (n < 0) {
      perror("badge");
      exit(1);
    }
    done += n;
  }
  sending = false;
  return unused;
}

// Averages each 10 x 10 block of Doom's 640 x 400 buffer into one badge pixel.
static void shrink(void) {
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      // Badge pixel (x, y) shows picture column y, row W - 1 - x.
      const pixel_t *block = DG_ScreenBuffer + (W - 1 - x) * SCALE * DOOMGENERIC_RESX + y * SCALE;
      unsigned r = 0, g = 0, b = 0;
      for (int dy = 0; dy < SCALE; dy++)
        for (int dx = 0; dx < SCALE; dx++) {
          pixel_t p = block[dy * DOOMGENERIC_RESX + dx];  // 0x00RRGGBB
          r += p >> 16 & 0xff;
          g += p >> 8 & 0xff;
          b += p & 0xff;
        }
      uint8_t *rgb = out + 6 + (y * W + x) * 3;
      rgb[0] = r / (SCALE * SCALE);
      rgb[1] = g / (SCALE * SCALE);
      rgb[2] = b / (SCALE * SCALE);
    }
}

void __wrap_DG_DrawFrame(void) {
  if (port < 0) {
    const char *path = getenv("BADGE_PORT");
    port = open(path ? path : "/dev/ttyUSB0", O_WRONLY | O_NOCTTY);
    if (port < 0) {
      perror("badge");
      exit(1);
    }
  }
  // A frame takes about 38 ms on the wire, longer than Doom takes to draw one,
  // so frames that come while the last one is still going out are dropped.
  if (!sending) {
    shrink();
    sending = true;
    pthread_t thread;
    pthread_create(&thread, NULL, send_frame, NULL);
    pthread_detach(thread);
  }
  __real_DG_DrawFrame();
}
