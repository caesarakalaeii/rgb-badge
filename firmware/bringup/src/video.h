// Videos played from flash, such as Bad Apple!! and a Doom demo: 64 x 40
// frames shown sideways (badge_set_wide), each pixel one of the video's
// palette of at most 128 colours. host/video.py writes them. A frame is a
// string of codes over its 2560 pixels, row by row from the top left:
// - 0x00 to 0x7F: one pixel of that colour;
// - 0x80 | n - 1: n pixels as they were in the frame before (n up to 64);
// - 0xC0 | n - 1: n more pixels of the colour of the last 0x00-0x7F code.
// Every key-th frame is a keyframe, which needs no frame before it, so
// playing can start there. The apps play at the video's own rate however
// fast frames come; middle pauses, top skips 10 s back, bottom 10 s on (to
// the keyframe at or before).
#pragma once
#include "badge_app.h"

constexpr int VIDEO_N = WIDE_W * WIDE_H;

struct Video {
  const uint8_t (*palette)[3];  // red, green, blue in LED levels at f.light == 1
  const uint8_t *data;          // the frames' codes, one after the other
  const uint32_t *keys;         // where in `data` each keyframe starts
  int colours, frames, key;
  int fps;
};

// An app's state while it plays one: all zero is the start.
struct VideoApp {
  uint8_t pix[VIDEO_N];  // the frame shown, as colours of the palette
  uint32_t at;           // where in data the next frame starts
  int next;              // the number of the next frame
  float t;               // seconds into the video
  bool paused;
};

inline int video_now(const VideoApp &a) { return a.next - 1; }

// Decodes the next frame over the one shown.
inline void video_next(VideoApp &a, const Video &v) {
  const uint8_t *s = v.data + a.at;
  uint8_t last = 0;
  for (int i = 0; i < VIDEO_N;) {
    uint8_t code = *s++;
    int n = (code & 63) + 1;
    if (n > VIDEO_N - i) n = VIDEO_N - i;
    if (code < 0x80) a.pix[i++] = last = code;
    else if (code < 0xC0) i += n;
    else memset(a.pix + i, last, n), i += n;
  }
  a.at = s - v.data;
  a.next++;
}

// Shows the keyframe at or before frame n: one frame to decode, however far.
inline void video_seek(VideoApp &a, const Video &v, int n) {
  a.next = n - n % v.key;
  a.at = v.keys[a.next / v.key];
  a.t = (float)a.next / v.fps;
  video_next(a, v);
}

inline void video_app_frame(VideoApp &a, const Video &v, BadgeFrame &f, BadgeGrb grb) {
  const int skip = 10 * v.fps;
  if (f.pressed & BADGE_MIDDLE) a.paused = !a.paused;
  if (f.pressed & BADGE_TOP) video_seek(a, v, video_now(a) > skip ? video_now(a) - skip : 0);
  if (f.pressed & BADGE_BOTTOM) video_seek(a, v, (video_now(a) + skip) % v.frames);
  if (!a.paused) a.t += f.dt;
  if (a.t * v.fps >= v.frames) a.t -= (float)v.frames / v.fps, a.at = 0, a.next = 0;  // from the start again
  int due = (int)(a.t * v.fps);
  while (a.next <= due && a.next < v.frames) video_next(a, v);

  uint8_t colour[128][3];
  for (int c = 0; c < v.colours; c++) badge_colour(f.light, v.palette[c], colour[c]);
  for (int y = 0; y < WIDE_H; y++)
    for (int x = 0; x < WIDE_W; x++) badge_set_wide(grb, x, y, colour[a.pix[y * WIDE_W + x]]);
  if (a.paused) {  // two bars at the top left
    static const uint8_t LIME[3] = {9, 16, 0};
    uint8_t lime[3];
    badge_colour(f.light, LIME, lime);
    for (int y = 1; y < 6; y++)
      for (int x = 1; x < 6; x++)
        if (x != 3) badge_set_wide(grb, x, y, lime);
  }
}
