// The fluid (src/fluid.h) as an app: gravity from the accelerometer; the
// top button pours in at the edge that is up, the bottom one lets out where
// the edge is down. It starts half full.
#pragma once
#include "badge_app.h"
#include "fluid.h"

constexpr int FLUID_POUR = 8;  // particles per frame while a button is held

struct FluidApp {
  Fluid f;
  int owed;  // particles of the first filling still to pour
};

inline void fluid_app_start(void *state, uint32_t) {
  FluidApp &a = *(FluidApp *)state;
  fluid_clear(a.f);
  a.owed = FLUID_MAX / 2;
}

inline void fluid_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  FluidApp &a = *(FluidApp *)state;
  float gx = f.acc[0], gy = f.acc[1];
  if (a.owed > 0) {
    int poured = fluid_pour(a.f, gx, gy, FLUID_POUR);
    a.owed -= poured > 1 ? poured : 1;
  }
  if (f.held & BADGE_TOP) fluid_pour(a.f, gx, gy, FLUID_POUR);
  if (f.held & BADGE_BOTTOM) fluid_drain(a.f, gx, gy, FLUID_POUR);
  fluid_step(a.f, gx, gy, fluid_clamp(f.dt, FLUID_DT, 3 * FLUID_DT));  // it moves by the time the frame took
  fluid_render(a.f, grb, f.light);
}

constexpr BadgeApp APP_FLUID = {"FLUID", BADGE_SHOW, sizeof(FluidApp), true, fluid_app_start, fluid_app_frame};
