// The mascot (src/mascot.h) as an app: tilt, shaking and sound move it; the
// top and bottom buttons make it brighter and dimmer.
#pragma once
#include "badge_app.h"
#include "mascot.h"

// As tuned on the badge on 2026-12-19: half of LED_MAX_LEVEL at LIGHT 4, gamma 1.6.
constexpr float MASCOT_BRIGHTNESS = 0.5f, MASCOT_GAMMA = 1.6f;
inline float mascot_gamma = MASCOT_GAMMA;  // the probe's 'g' command sets it

struct MascotApp {
  Mascot m;
  MascotEar ear;
  MascotLook look;
  float look_light, look_gamma;  // what `look` was made for
  uint8_t canvas[MASCOT_CW * MASCOT_CH];
};

inline void mascot_app_start(void *state, uint32_t) {
  MascotApp &a = *(MascotApp *)state;
  mascot_begin(a.m);
  mascot_ear_begin(a.ear);
}

inline void mascot_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  MascotApp &a = *(MascotApp *)state;
  if (f.pressed & BADGE_TOP) f.light_step = 1;
  if (f.pressed & BADGE_BOTTOM) f.light_step = -1;
  if (a.look_light != f.light || a.look_gamma != mascot_gamma) {
    mascot_look(a.look, fminf(MASCOT_BRIGHTNESS * f.light, 1), mascot_gamma, true);
    a.look_light = f.light, a.look_gamma = mascot_gamma;
  }
  bool beat;
  float loud = mascot_listen(a.ear, f.sound, f.sound_n, f.dt, beat);
  if (a.m.time < 4) loud = 0, beat = false;  // at first the fan is still coming up and the ear finding its level
  mascot_update(a.m, f.acc[0], f.acc[1], f.acc[2], loud, beat, f.dt);
  mascot_draw(a.m, a.canvas);
  mascot_show(a.canvas, a.look, mascot_clamp(0.4f + 0.12f * sinf(a.m.time * 1.3f) + 0.5f * fmaxf(loud, a.m.nod), 0, 1), grb);
}

constexpr BadgeApp APP_MASCOT = {"MASCOT", BADGE_SHOW, sizeof(MascotApp), true, mascot_app_start, mascot_app_frame};
