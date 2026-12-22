// The mascot without a badge: runs src/mascot.h through a script and writes
// the frames, for host/mascot_preview.py to turn into a picture.
//
//   g++ -std=c++17 -O2 -Isrc -o /tmp/mascot_preview host/mascot_preview.cpp
//   /tmp/mascot_preview BRIGHTNESS GAMMA DITHER EVERY < script > frames
//
// A script line: SECONDS TILT_DEGREES [LOUD [BEATS_PER_SECOND [SHAKE_G [FLAT]]]].
// Over SECONDS the badge turns from where it was to TILT_DEGREES (positive:
// its right edge goes down). Every EVERYth frame of 60 a second is written:
// 40 by 64 LEDs, red, green and blue as the levels the LEDs would get.
#include <cstdio>
#include <cstdlib>
#include "mascot.h"

int main(int argc, char **argv) {
  static Mascot m;
  static uint8_t canvas[MASCOT_CW * MASCOT_CH], grb[LANES][LANE_LEDS * 3];
  MascotLook look;
  mascot_look(look, atof(argv[1]), atof(argv[2]), atoi(argv[3]));
  int every = atoi(argv[4]), frame = 0;
  mascot_begin(m);
  float tilt = 0, seconds, to, loud, bps, shake, flat;
  char line[200];
  while (fgets(line, sizeof line, stdin)) {
    loud = bps = shake = flat = 0;
    if (sscanf(line, "%f %f %f %f %f %f", &seconds, &to, &loud, &bps, &shake, &flat) < 2) continue;
    int frames = (int)(seconds * 60);
    for (int n = 0; n < frames; n++, frame++) {
      float a = (tilt + (to - tilt) * (n + 1) / frames) * MASCOT_PI / 180, g = flat ? 0.05f : 1;
      float jolt = shake * (frame & 1 ? 1 : -1);
      bool beat = bps > 0 && (int)(frame * bps / 60) != (int)((frame - 1) * bps / 60);
      mascot_update(m, g * sinf(a) + jolt, g * cosf(a), flat ? 1 : 0, loud, beat, 1 / 60.0f);
      if (frame % every) continue;
      mascot_draw(m, canvas);
      mascot_show(canvas, look, 0.4f + 0.6f * loud, grb);
      for (int y = 0; y < LED_H; y++)
        for (int x = 0; x < LED_W; x++) {
          const uint8_t *led = led_pixel(grb, x, y);
          const uint8_t rgb[3] = {led[1], led[0], led[2]};
          fwrite(rgb, 1, 3, stdout);
        }
    }
    tilt = to;
  }
}
