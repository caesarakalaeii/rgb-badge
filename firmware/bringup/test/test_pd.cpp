// Host check of src/hardware/pd.h, src/hardware/led.h, src/hardware/spectrum.h, src/effects/fluid.h, src/effects/mascot.h and src/core/badge.h:
//   g++ -std=c++17 -O2 -Isrc -o /tmp/test_pd test/test_pd.cpp && /tmp/test_pd
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "core/badge.h"
#include "core/live_picture.h"
#include "effects/fluid.h"
#include "hardware/led.h"
#include "effects/mascot.h"
#include "hardware/pd.h"
#include "hardware/spectrum.h"
#include "hardware/wifi_pick.h"
#include <string>
#include "card.h"

// The badge's mode asks its platform for memory; this one counts the blocks
// and can run out.
static int badge_blocks;
static bool badge_out_of_memory;
void *badge_alloc(size_t bytes, bool) {
  if (badge_out_of_memory) return nullptr;
  badge_blocks++;
  return malloc(bytes);
}
void badge_free(void *p) {
  if (p) badge_blocks--;
  free(p);
}

int main() {
  // Fixed 5 V, 3 A in an SPR slot: detect, fixed, current code 8, 50 x 100 mV.
  Pdo p = pdo_decode(1, 0xA032);
  assert(p.detected && !p.apdo && p.mv == 5000 && p.ma == 3000 && p.current_code == 8);

  // Fixed 28 V, 5 A in an EPR slot: the voltage unit is 200 mV there.
  p = pdo_decode(8, 0xBC8C);
  assert(p.detected && !p.apdo && p.mv == 28000 && p.ma == 5000 && p.current_code == 15);

  // PPS up to 21 V, 5 A: an APDO, which this probe does not request.
  p = pdo_decode(5, 0xFCD2);
  assert(p.detected && p.apdo && p.mv == 21000);

  // An empty slot.
  assert(!pdo_decode(3, 0x0000).detected);

  // Current codes: 1.00 A at 0, 0.25 A steps, and 5.00 A at 15.
  assert(pdo_decode(1, 0x8032).ma == 1000);
  assert(pdo_decode(1, 0x8032 | 14 << 10).ma == 4500);

  // PD_REQMSG: PDO index in 15:12, current code in 11:8, no voltage for a fixed PDO.
  assert(pd_request_fixed(2, 8) == 0x2800);
  assert(pd_request_fixed(8, 15) == 0x8F00);

  // Only offered, fixed PDOs up to 28 V may be requested: the board's VBUS
  // parts stop there, and a 240 W source also offers 36 V (0xBCB4) and 48 V.
  assert(pd_requestable(pdo_decode(2, 0xA05A)));   // 9 V
  assert(pd_requestable(pdo_decode(8, 0xBC8C)));   // 28 V
  assert(!pd_requestable(pdo_decode(9, 0xBCB4)));  // 36 V
  assert(!pd_requestable(pdo_decode(5, 0xFCD2)));  // PPS
  assert(!pd_requestable(pdo_decode(2, 0x205A)));  // not detected

  // The 5 V buck may run only on a contract of 9 V or more, and only while
  // the rail current and the hotter TMP102 stay under the limits given.
  assert(rail_ok(9000, 0.0, 26.0, 1.0, 70.0));
  assert(rail_ok(20000, 1.0, 70.0, 1.0, 70.0));
  assert(!rail_ok(5000, 0.0, 26.0, 1.0, 70.0));   // 5 V contract
  assert(!rail_ok(-50, 0.0, 26.0, 1.0, 70.0));    // AP33772S not answering
  assert(!rail_ok(3276750, 0.0, 26.0, 1.0, 70.0));  // FFFF read off a disturbed bus
  assert(!rail_ok(20000, 1.1, 26.0, 1.0, 70.0));  // too much current
  assert(!rail_ok(20000, 0.0, 70.5, 1.0, 70.0));  // too hot

  // What a contract can feed into the 5 V rail: 90 % of its power, and never
  // more than the buck's 26 A. A register that could not be read arrives
  // negative and gives 0, also when both are negative (a positive product).
  assert(fabs(rail_budget_a(20000, 3000) - 10.8) < 1e-9);
  assert(fabs(rail_budget_a(9000, 3000) - 4.86) < 1e-9);
  assert(fabs(rail_budget_a(28000, 5000) - 25.2) < 1e-9);  // 140 W stays under the rating
  assert(rail_budget_a(48000, 5000) == 26.0);              // 43.2 A, cut to the rating
  assert(rail_budget_a(20000, 0) == 0);
  assert(rail_budget_a(-50, 3000) == 0);   // VREQ not read
  assert(rail_budget_a(20000, -10) == 0);  // IREQ not read
  assert(rail_budget_a(-50, -10) == 0);

  // Eight lanes at once through an 8-bit parallel bus: every LED bit takes
  // four bus bytes of 312.5 ns (3.2 MHz), with lane n on bus bit n-1. All
  // lanes high, then the bit itself twice, then all low: a zero is 312 ns
  // high, a one 937 ns, every bit 1.25 us.
  static uint8_t grb[LANES][LANE_LEDS * 3], slots[LED_SLOT_BYTES];
  assert(LED_SLOT_BYTES == 320 * 24 * 4 + LED_TAIL_BYTES);
  lanes_encode(slots, grb);  // a dark frame
  for (int i = 0; i < 320 * 24 * 4; i += 4)
    assert(slots[i] == 0xFF && !slots[i + 1] && !slots[i + 2] && !slots[i + 3]);
  for (int i = 320 * 24 * 4; i < LED_SLOT_BYTES; i++) assert(!slots[i]);  // the lines end low

  // The top bit of the first byte goes out first: lane 3's first LED with
  // 0x80 there sets bus bit 2 in the first LED bit only.
  grb[2][0] = 0x80;
  // The last bit out is the bottom bit of the last byte: lane 8's last LED.
  grb[7][LANE_LEDS * 3 - 1] = 0x01;
  lanes_encode(slots, grb);
  assert(slots[0] == 0xFF && slots[1] == 0x04 && slots[2] == 0x04 && slots[3] == 0x00);
  assert(slots[4] == 0xFF && slots[5] == 0x00);
  const uint8_t *last = slots + 320 * 24 * 4 - 4;
  assert(last[0] == 0xFF && last[1] == 0x80 && last[2] == 0x80 && last[3] == 0x00);

  // A lane's LEDs take green, red, blue; white at a level is the same byte
  // three times, so lane_white() needs no order.
  lane_white(grb[0], 7);
  assert(grb[0][0] == 7 && grb[0][LANE_LEDS * 3 - 1] == 7);

  // What a lane of 320 LEDs is expected to draw on top of its idle current
  // when all show white at a level: 5.85 mA per colour at full level, as
  // measured, so level 64 adds 1.41 A and a full white lane 5.6 A.
  assert(lane_amps(0) == 0);
  assert(fabs(lane_amps(255) - 5.616) < 1e-9);
  assert(fabs(lane_amps(64) - 1.4095) < 1e-3);
  const int some[LANES] = {16, 0, 0, 0, 0, 0, 0, 64}, none[LANES] = {};
  assert(fabs(lanes_amps(some) - lane_amps(16) - lane_amps(64)) < 1e-9);
  assert(lanes_amps(none) == 0);

  // The microphone's spectrum: 1024 samples at 16 kHz, Hann-windowed, as
  // mean-square per bin, so that a tone's power lands in its octave band
  // whatever its level. A 1 kHz sine of amplitude 0.5 has a mean-square of
  // 0.125; the bands are centred on 31 Hz ... 8 kHz.
  static float x[SPEC_N], acc[SPEC_N / 2 + 1];
  double band[SPEC_BANDS];
  for (int windows = 1; windows <= 2; windows++) {  // the same tone twice: the average stays
    for (int i = 0; i < SPEC_N; i++) x[i] = 0.5f * sinf(2 * M_PI * 1000 * i / SPEC_HZ);
    spectrum_add(x, acc);
    spectrum_bands(acc, windows, band);
    assert(fabs(band[5] - 0.125) < 0.002);  // 1 kHz
    for (int b = 0; b < SPEC_BANDS; b++) assert(b == 5 || band[b] < 1e-5);
    assert(fabs(spectrum_peak_hz(acc) - 1000) < SPEC_HZ / SPEC_N);
  }
  // 125 Hz is the centre of the third band (88 to 177 Hz). A window of
  // 64 ms smears a tone over about 60 Hz, so one nearer a band's edge
  // would show in the neighbour as well.
  for (int i = 0; i < SPEC_N; i++) x[i] = 0.1f * sinf(2 * M_PI * 125 * i / SPEC_HZ);
  for (float &a : acc) a = 0;
  spectrum_add(x, acc);
  spectrum_bands(acc, 1, band);
  assert(fabs(band[2] - 0.005) < 0.0002 && band[1] < 1e-4 && band[3] < 1e-4);

  // Where an LED's bytes are in a frame: (0, 0) is top left as seen from
  // the front, lane 1 is the top eight rows, and a lane snakes.
  static uint8_t frame[LANES][LANE_LEDS * 3];
  assert(LED_W == 40 && LED_H == 64);
  assert(led_pixel(frame, 0, 0) == frame[0] && led_pixel(frame, 39, 0) == frame[0] + 39 * 3);
  assert(led_pixel(frame, 39, 1) == frame[0] + 40 * 3 && led_pixel(frame, 0, 1) == frame[0] + 79 * 3);  // row 1 runs back
  assert(led_pixel(frame, 0, 8) == frame[1] && led_pixel(frame, 0, 63) == frame[7] + 319 * 3);
  // A picture's pixel: red, green, blue become green, red, blue, and nothing passes LED_MAX_LEVEL.
  const uint8_t orange[3] = {200, 9, 0};
  led_set(frame, 39, 1, orange);
  assert(frame[0][40 * 3] == 9 && frame[0][40 * 3 + 1] == LED_MAX_LEVEL && frame[0][40 * 3 + 2] == 0 && LED_MAX_LEVEL == 16);

  // The fluid. Gravity is given in g, x to the right and y down as seen
  // from the front. Pouring from the edge that is up: all of it arrives.
  static Fluid f;
  fluid_clear(f);
  while (f.n < 1500) assert(fluid_pour(f, 0, 1, 6) == 6), fluid_step(f, 0, 1);
  auto run = [&](float gx, float gy, int steps) {
    for (int s = 0; s < steps; s++) fluid_step(f, gx, gy);
    for (int i = 0; i < f.n; i++)  // every particle stays inside the walls, and no number goes bad
      assert(f.px[i] >= 1 && f.px[i] <= FLUID_NX - 1 && f.py[i] >= 1 && f.py[i] <= FLUID_NY - 1 && std::isfinite(f.pu[i] + f.pv[i]));
  };
  auto wet = [&](int i, int j) { return f.density[i * FLUID_NY + j] > FLUID_REST / 2; };
  // Least-squares slope of the surface, in cells down per cell to the right.
  auto slope = [&] {
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int m = 0;
    for (int i = 1; i < FLUID_NX - 1; i++)
      for (int j = 1; j < FLUID_NY - 1; j++)
        if (wet(i, j)) {
          sx += i, sy += j, sxx += i * i, sxy += i * j, m++;
          break;
        }
    return (m * sxy - sx * sy) / (m * sxx - sx * sx);
  };
  auto centre = [&](const float *p) {
    double sum = 0;
    for (int i = 0; i < f.n; i++) sum += p[i];
    return sum / f.n;
  };
  // Upright and left alone it lies level in the bottom third, and is not
  // squeezed: 1500 particles take about 1500 / FLUID_REST cells.
  run(0, 1, 900);
  int cells = 0;
  for (int c = 0; c < FLUID_CELLS; c++) cells += f.type[c] == FLUID_WATER;
  assert(f.n == 1500 && cells > 650 && cells < 850);
  assert(fabs(slope()) < 0.06 && !wet(20, 30) && wet(1, FLUID_NY - 2) && wet(FLUID_NX - 2, FLUID_NY - 2));
  // Its frame: the bottom row lit at full blue, the top dark, nothing above 16.
  fluid_render(f, frame);
  assert(led_pixel(frame, 0, 63)[2] == 16 && led_pixel(frame, 39, 63)[2] == 16 && led_pixel(frame, 20, 0)[2] == 0);
  for (auto &lane : frame)
    for (uint8_t value : lane) assert(value <= 16);
  assert(fluid_max_amps() > 2.0 && fluid_max_amps() < 2.5);
  // Tilted by 30 degrees, left side down, the surface follows: it drops by
  // tan 30 = 0.577 cells per cell towards the right, averaged over the
  // sloshing that is left after ten seconds.
  run(-0.5f, 0.866f, 600);
  double mean_slope = 0;
  for (int s = 0; s < 160; s++) run(-0.5f, 0.866f, 1), mean_slope += slope() / 160;
  assert(fabs(mean_slope - 0.577) < 0.1);
  // On its left edge the water lies along that edge, upside down along the top.
  run(-1, 0, 600);
  assert(centre(f.px) < 9);
  run(0, -1, 600);
  assert(centre(f.py) < 13);
  // Lying flat it has no gravity to follow, and nothing breaks.
  run(0, 0, 300);
  assert(f.n == 1500);
  // Filling stops when the particles run out; the drain at the edge that
  // is down empties it.
  int poured = 0;
  for (int s = 0; s < 600; s++) poured += fluid_pour(f, 0, 1, 6), fluid_step(f, 0, 1);
  assert(poured == FLUID_MAX - 1500 && f.n == FLUID_MAX && fluid_pour(f, 0, 1, 6) == 0);
  run(0, 1, 300);
  for (int s = 0; s < FLUID_MAX / 6; s++) assert(fluid_drain(f, 0, 1, 6) == 6), fluid_step(f, 0, 1);
  assert(f.n == 0 && fluid_drain(f, 0, 1, 6) == 0);
  run(0, 1, 2);
  fluid_render(f, frame);
  for (auto &lane : frame)
    for (uint8_t value : lane) assert(value == 0);

  // The mascot. Held upright and left alone it is calm, hands away.
  static Mascot m;
  static uint8_t canvas[MASCOT_CW * MASCOT_CH];
  MascotLook look;
  mascot_begin(m);
  auto hold = [&](float degrees, float seconds, float loud = 0, float beats_per_second = 0, float shake = 0, bool flat = false) {
    for (int n = 0; n < seconds * 60; n++) {
      float a = degrees * MASCOT_PI / 180, g = flat ? 0.03f : 1;
      bool beat = beats_per_second > 0 && (int)(n * beats_per_second / 60) != (int)((n + 1) * beats_per_second / 60);
      mascot_update(m, g * sinf(a) + (n & 1 ? shake : -shake), g * cosf(a), flat ? 1 : 0, loud, beat, 1 / 60.0f);
    }
  };
  hold(0, 3);
  assert(m.mood == MM_CALM && m.hand < 0.01f && fabsf(m.head) < 0.08f && m.strain < 0.01f);
  // Tilted by 30 degrees either way the head turns back by as much: it stays level.
  hold(30, 3);
  assert(fabsf(m.head + 30 * MASCOT_PI / 180) < 0.08f && m.mood == MM_CALM);
  hold(-30, 3);
  assert(fabsf(m.head - 30 * MASCOT_PI / 180) < 0.08f);
  // Past what the neck can do the head stops, and a hand takes the side of the frame that is up.
  hold(100, 3);
  assert(m.head < -MASCOT_NECK_MAX + 0.1f && m.head > -MASCOT_NECK_MAX - 0.1f && m.mood == MM_STRAIN && m.hand > 0.95f && m.hand_side == -1);
  hold(180, 3);
  assert(m.mood == MM_PANIC && m.hand > 0.95f && fabsf(fabsf(m.goggles) - MASCOT_PI) < 0.4f);  // goggles hang over the face
  hold(0, 4);
  assert(m.mood == MM_CALM && m.hand < 0.02f && fabsf(m.goggles) < 0.5f);
  // Shaking frightens it and leaves it dizzy; music makes it nod; left lying it falls asleep, and wakes with a start.
  hold(0, 0.3f, 0, 0, 0.5f);
  assert(m.mood == MM_SHOCK);
  hold(0, 1.5f, 0, 0, 0.5f);
  hold(0, 0.5f);
  assert(m.mood == MM_DIZZY);
  hold(0, 4);
  hold(0, 4, 0.2f, 2);
  assert(m.mood == MM_GROOVE);
  hold(0, 8);
  hold(0, MASCOT_ASLEEP_S + 2, 0, 0, 0, true);
  assert(m.mood == MM_ASLEEP && m.face.eye < 0.1f);
  hold(20, 0.1f);
  assert(m.mood == MM_SHOCK);
  // Drawing never leaves the canvas or the colours, however it is held, and the light obeys the brightness.
  mascot_look(look, 0.5f, 1.6f, true);
  for (int degrees = -180; degrees <= 180; degrees += 9) {
    hold(degrees, 0.4f, 0.5f, 2, degrees % 2 ? 0.5f : 0);
    static uint8_t guarded[MASCOT_CW * MASCOT_CH + 16];
    memset(guarded, 0xAA, sizeof guarded);
    mascot_draw(m, guarded + 8);
    for (int i = 0; i < 8; i++) assert(guarded[i] == 0xAA && guarded[sizeof guarded - 1 - i] == 0xAA);
    for (int i = 0; i < MASCOT_CW * MASCOT_CH; i++) assert(guarded[8 + i] < MC_COUNT);
    mascot_show(guarded + 8, look, 1, frame);
    for (auto &lane : frame)
      for (uint8_t value : lane) assert(value <= LED_MAX_LEVEL / 2);
  }
  hold(0, 3);
  mascot_draw(m, canvas);
  mascot_look(look, 1, 1, false);
  mascot_show(canvas, look, 1, frame);
  assert(led_pixel(frame, 20, 60)[0] > 10 && led_pixel(frame, 20, 5)[0] == 0 && led_pixel(frame, 0, 20)[0] == 0);  // shirt below, dark above
  // Its ear: against a steady noise nothing is loud; much more noise is; a thump of bass in it is a beat.
  MascotEar ear;
  mascot_ear_begin(ear);
  static float sound[267];
  uint32_t noise = 1;
  bool beat = false, any_beat = false;
  auto listen = [&](float level, float thump) {
    for (int i = 0; i < 267; i++) {
      noise = noise * 1664525u + 1013904223u;
      sound[i] = level * ((noise >> 8) / 8388608.0f - 1) + thump * sinf(2 * MASCOT_PI * 60 * i / 16000.0f);
    }
    return mascot_listen(ear, sound, 267, 1 / 60.0f, beat);
  };
  float loudness = 0;
  for (int n = 0; n < 300; n++) loudness = listen(0.02f, 0), any_beat |= beat;
  assert(loudness < 0.05f && !any_beat);
  for (int n = 0; n < 10; n++) loudness = listen(0.3f, 0);
  assert(loudness > 0.5f);
  for (int n = 0; n < 300; n++) listen(0.02f, 0);
  listen(0.02f, 0.2f);
  assert(beat);

  // The badge's mode (src/core/badge.h): a menu over the apps (src/core/apps.h).
  {
    static Badge b;
    static uint8_t out[LANES][LANE_LEDS * 3];
    BadgeInput in = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, 1, nullptr};
    const int MASCOT = badge_app_index("MASCOT"), FLUID = badge_app_index("FLUID");
    assert(MASCOT >= 0 && FLUID >= 0);
    auto run = [&](uint8_t buttons, int frames) {  // buttons held for some frames, then let go for one
      for (int i = 0; i < frames; i++) in.buttons = buttons, badge_frame(b, in, out);
      in.buttons = 0, badge_frame(b, in, out);
    };
    auto press = [&](uint8_t button) { run(button, 1); };
    auto menu = [&] { run(BADGE_MIDDLE, (int)(BADGE_MENU_HOLD_S * 60) + 1); };
    auto go = [&](int8_t line) {  // down the menu to a line
      for (int i = 0; i < 2 * BADGE_LINES_MAX && b.sel != badge_line_of(b, line); i++) press(BADGE_BOTTOM);
      assert(b.sel == badge_line_of(b, line));
    };
    auto lit = [&](int y0, int y1) {
      int n = 0;
      for (int y = y0; y < y1; y++)
        for (int x = 0; x < LED_W; x++) n += (led_pixel(out, x, y)[0] | led_pixel(out, x, y)[1] | led_pixel(out, x, y)[2]) > 0;
      return n;
    };
    auto peak = [&] {
      int most = 0;
      for (auto &lane : out)
        for (uint8_t value : lane) most = value > most ? value : most;
      return most;
    };
    auto light = [&] {
      long sum = 0;
      for (auto &lane : out)
        for (uint8_t value : lane) sum += value;
      return sum;
    };
    auto fluid = [&] { return ((FluidApp *)b.state)->f.n; };
    // Every glyph the menu needs is there, and every app's name fits a menu line.
    for (const char *c = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789>-"; *c; c++) assert(badge_glyph(*c));
    for (const BadgeApp &app : BADGE_APPS) {
      assert(strlen(app.name) <= 9 && app.frame);
      for (const char *c = app.name; *c; c++) assert(badge_glyph(*c));
    }
    // Settings as from a store that was never written: an app it does not have, no brightness.
    b.set = {200, 0, 7, 9, {}, 0, "", 5, {}};
    badge_begin(b, 1);
    assert(b.set.app == 0 && b.set.brightness == 1 && b.set.sound == 1 && b.set.wifi == BADGE_WIFI_OFF && !b.menu);
    assert(BADGE_DEFAULTS.wifi == 0);  // Wi-Fi is off until the menu switches it on
    badge_end(b);
    b.set = BADGE_DEFAULTS;
    b.set.app = MASCOT;
    assert(badge_begin(b, 1));
    run(0, 60);
    assert(b.live && badge_blocks == 1 && lit(0, LED_H) > 300);
    // In an app all three buttons are the app's: a short middle press stays there. Held for
    // BADGE_MENU_HOLD_S it opens the menu at the running app (a bar on the top row counts the time
    // down): the cursor and its line in lime, the others grey.
    press(BADGE_MIDDLE);
    assert(!b.menu);
    for (int i = 0; i < (int)(BADGE_MENU_HOLD_S * 60) - 30; i++) in.buttons = BADGE_MIDDLE, badge_frame(b, in, out);
    assert(!b.menu && led_pixel(out, 0, 0)[0] && !led_pixel(out, LED_W - 1, 0)[0]);
    run(BADGE_MIDDLE, 31);
    assert(b.menu && b.sel == badge_line_of(b, MASCOT) && lit(0, LED_H) < 700);
    bool cursor = false, grey = false;
    for (int y = 0; y < LED_H; y++) {
      const uint8_t *c = led_pixel(out, 0, y), *t = led_pixel(out, 4, y);
      cursor |= c[0] == 16 && c[2] == 0;
      grey |= t[0] && t[0] == t[1] && t[1] == t[2];
    }
    assert(cursor && grey);
    // Down to the fluid and choose it: the mascot's memory goes, the fluid's comes, and the water settles at the bottom.
    go(FLUID);
    press(BADGE_MIDDLE);
    assert(!b.menu && b.set.app == FLUID && b.live && badge_blocks == 1);
    run(0, 300);
    assert(fluid() == FLUID_MAX / 2 && lit(LED_H - 16, LED_H) > 2 * lit(0, 16));
    // The top button pours in while held, the bottom one lets out.
    int before = fluid();
    run(BADGE_TOP, 10);
    assert(fluid() == before + 10 * FLUID_POUR);
    run(BADGE_BOTTOM, 20);
    assert(fluid() == before - 10 * FLUID_POUR);
    // The brightness: the menu's LIGHT line, changed with top and bottom after a middle press; never past the steps.
    long tuned = light();
    menu();
    go(BADGE_LINE_LIGHT);
    press(BADGE_MIDDLE);
    assert(b.edit);
    for (int i = 0; i < 10; i++) press(BADGE_TOP);
    assert(b.set.brightness == BADGE_LEVELS && b.sel == badge_line_of(b, BADGE_LINE_LIGHT));
    press(BADGE_MIDDLE);
    assert(!b.edit);
    // Sound on and off with a middle press; the cursor skips the headings and wraps round.
    go(BADGE_LINE_SOUND);
    press(BADGE_MIDDLE);
    assert(b.set.sound == 0);
    // Wi-Fi: joining a network, the badge's own, and off again. MEET cannot be switched beside the badge's own.
    go(BADGE_LINE_WIFI);
    press(BADGE_MIDDLE);
    assert(b.set.wifi == BADGE_WIFI_JOIN);
    press(BADGE_MIDDLE);
    assert(b.set.wifi == BADGE_WIFI_OWN);
    go(BADGE_LINE_MEET);
    press(BADGE_MIDDLE);
    assert(b.set.meet == 0);
    go(BADGE_LINE_WIFI);
    press(BADGE_MIDDLE);
    assert(b.set.wifi == BADGE_WIFI_OFF);
    // Meeting other badges too.
    go(BADGE_LINE_MEET);
    press(BADGE_MIDDLE);
    assert(b.set.meet == 1);
    press(BADGE_MIDDLE);
    assert(b.set.meet == 0);
    // The settings page's buttons work the same, but cannot open SETUP, nor close it.
    auto page = [&](uint8_t button, int frames) {
      in.page_buttons = button;
      for (int i = 0; i < frames; i++) badge_frame(b, in, out);
      in.page_buttons = 0, badge_frame(b, in, out);
    };
    go(BADGE_LINE_SOUND);
    page(BADGE_MIDDLE, 1);
    assert(b.set.sound == 1);
    page(BADGE_MIDDLE, 1);
    go(BADGE_LINE_SHOW + 1 + b.set.app);
    page(BADGE_MIDDLE, 1);
    assert(!b.menu && b.live);
    page(BADGE_MIDDLE, (int)(BADGE_MENU_HOLD_S * 60) + 1);
    assert(b.menu);
    go(BADGE_LINE_SETUP);
    page(BADGE_MIDDLE, 1);
    assert(!b.setup && b.menu);
    // Upside down it shows the link's QR code, once there is one and it is switched on. The app waits.
    go(BADGE_LINE_SHOW + 1 + b.set.app);
    press(BADGE_MIDDLE);
    auto lean = [&](float down, int frames) {
      in.acc[1] = down;
      for (int i = 0; i < frames; i++) badge_frame(b, in, out);
    };
    b.link_qr = {33, {1}};
    lean(-1, 60);
    assert(!b.flipped);
    b.set.flip = 1;
    lean(-1, 20);
    assert(!b.flipped);
    lean(-1, 20);
    assert(b.flipped && b.live);
    int paper = 0;
    for (int y = 0; y < LED_H; y++)
      for (int x = 0; x < LED_W; x++) paper += led_pixel(out, x, y)[0] == led_pixel(out, x, y)[1] && led_pixel(out, x, y)[0] > 0;
    assert(paper == LED_W * LED_W - 1 && !led_pixel(out, LED_W - 1 - 3, LED_H - 1 - (12 + 3))[0]);
    static uint8_t packed[LIVE_PICTURE];
    live_pack(out, packed);
    assert(packed[0] == 0 && packed[12 * LED_W * 3 / 2] == (led_pixel(out, 0, 12)[1] << 4 | led_pixel(out, 0, 12)[0]));
    lean(0, 60);
    assert(b.flipped);
    menu();
    assert(b.menu && lit(0, 8) > 0);
    go(BADGE_LINE_SHOW + 1 + b.set.app);
    press(BADGE_MIDDLE);
    lean(1, 40);
    assert(!b.flipped && b.live);
    b.link_qr.n = 0;
    lean(-1, 60);
    assert(!b.flipped);
    lean(1, 1);
    b.set.flip = 0;
    menu();
    // SETUP stops the app and shows its screen until a button; the last line, so the cursor wraps.
    go(BADGE_LINE_SETUP);
    press(BADGE_MIDDLE);
    assert(b.setup && !b.live && !b.menu && badge_blocks == 0);
    assert(!strcmp(b.screen.lines[0], "SETUP") && !strcmp(b.screen.lines[1], "WAIT"));
    for (auto [ms, text] : {std::pair<uint32_t, const char *>{20000, "WAIT 20"}, {19001, "WAIT 20"}, {19000, "WAIT 19"}, {1, "WAIT 1"}, {0, "JOINING"}}) {
      setup_wait(b.screen, ms);
      assert(!strcmp(b.screen.lines[1], text));
    }
    page(BADGE_TOP, 5), page(BADGE_TOP | BADGE_BOTTOM, 5);
    assert(b.setup && !b.setup_reset);
    press(BADGE_TOP);
    assert(!b.setup && b.live && !b.menu && badge_blocks == 1);
    // Top and bottom together, the one a little after the other, ask for a new network instead; SETUP stays open.
    badge_setup_open(b), run(0, 2);
    in.buttons = BADGE_TOP;
    for (int i = 0; i < 6; i++) badge_frame(b, in, out);
    assert(b.setup && !b.setup_reset);
    in.buttons = BADGE_TOP | BADGE_BOTTOM, badge_frame(b, in, out);
    assert(b.setup && b.setup_reset);
    b.setup_reset = false;
    in.buttons = BADGE_BOTTOM, badge_frame(b, in, out);
    in.buttons = BADGE_TOP | BADGE_BOTTOM, badge_frame(b, in, out);  // a contact that bounces
    in.buttons = BADGE_TOP, badge_frame(b, in, out);
    run(0, 2);
    assert(b.setup && !b.setup_reset);
    // One after the other is not together: the first closes it.
    press(BADGE_BOTTOM);
    assert(!b.setup && !b.setup_reset && b.live);
    // The middle button that chose SETUP does not close it when it is let go.
    in.buttons = BADGE_MIDDLE, badge_frame(b, in, out);
    badge_setup_open(b), badge_frame(b, in, out), run(0, 1);
    assert(b.setup);
    press(BADGE_MIDDLE);
    assert(!b.setup && b.live && !b.menu);
    menu();
    go(BADGE_LINE_SETUP);
    press(BADGE_BOTTOM);
    assert(b.sel == 1);
    press(BADGE_TOP);
    assert(b.sel == badge_line_of(b, BADGE_LINE_SETUP));
    // Left alone, the menu closes on the app it was opened over, now brighter but never above LED_MAX_LEVEL.
    run(0, (int)(BADGE_MENU_IDLE_S * 60) + 2);
    assert(!b.menu && b.set.app == FLUID);
    run(BADGE_TOP, 60);
    assert(light() > tuned * 3 / 2 && peak() <= LED_MAX_LEVEL);
    // Back to the mascot, whose top and bottom buttons are the brightness.
    menu();
    go(MASCOT);
    press(BADGE_MIDDLE);
    assert(b.set.app == MASCOT && b.live && badge_blocks == 1);
    press(BADGE_BOTTOM);
    assert(b.set.brightness == BADGE_LEVELS - 1);
    // Where holding the middle button is part of the game, the menu takes longer to open.
    for (const char *name : {"SNAKE", "DASH", "BLEND", "DOOM"}) {
      const float hold = strcmp(name, "SNAKE") ? BADGE_MENU_HOLD_LONG_S : BADGE_MENU_HOLD_S;
      badge_choose(b, badge_app_index(name));
      run(BADGE_MIDDLE, (int)(hold * 60) - 5);
      assert(!b.menu);
      run(BADGE_MIDDLE, (int)(hold * 60) + 1);
      assert(b.menu);
    }
    // No memory for an app: the menu stays open instead, and the app can be chosen again later.
    badge_end(b);
    assert(badge_blocks == 0);
    badge_out_of_memory = true;
    assert(!badge_begin(b, 1) && b.menu);
    run(0, (int)(BADGE_MENU_IDLE_S * 60) + 2);
    assert(b.menu && lit(0, LED_H) > 0);
    badge_out_of_memory = false;
    press(BADGE_MIDDLE);
    assert(!b.menu && b.live);
    badge_end(b);
    assert(badge_blocks == 0);
    // Every app runs on the host without the badge: through its first seconds, held, tilted,
    // shaken, turned and talked to, with every button; never above LED_MAX_LEVEL. The time a
    // frame takes is printed: the badge takes some 90 times longer (the mascot: 90 us here, 8 ms there).
    static float noise[267];
    for (int i = 0; i < 267; i++) noise[i] = 0.3f * sinf(i * 0.7f) * sinf(i * 0.013f);
    for (int app = 0; app < BADGE_APP_COUNT; app++) {
      b.set = BADGE_DEFAULTS;
      b.set.app = app;
      assert(badge_begin(b, 7 + app));
      clock_t t0 = clock();
      for (int i = 0; i < 1200; i++) {
        float a = 0.002f * i * i;
        in.acc[0] = sinf(a) + (i % 300 < 20 ? (i & 1 ? 0.6f : -0.6f) : 0), in.acc[1] = cosf(a), in.acc[2] = i > 900 ? 1 : 0;
        in.gyro[0] = 30 * sinf(i * 0.01f), in.gyro[1] = 40 * cosf(i * 0.013f), in.gyro[2] = 0.24f * i;
        in.sound = noise, in.sound_n = i % 2 ? 267 : 0, in.seed = i * 2654435761u;
        in.buttons = (uint8_t)((i / 7) % 8 & ~(i % 400 < 300 ? 0 : BADGE_MIDDLE));  // the middle one never held for 2.5 s
        badge_frame(b, in, out);
        assert(peak() <= LED_MAX_LEVEL && !b.menu);
      }
      printf("  %-9s %5.0f us a frame on this host, %6u bytes of state\n", BADGE_APPS[app].name,
             (clock() - t0) * 1e6 / CLOCKS_PER_SEC / 1200, (unsigned)BADGE_APPS[app].bytes);
      badge_end(b);
      assert(badge_blocks == 0);
    }
    in = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, 1, nullptr};
  }

  // Wi-Fi (src/hardware/wifi_pick.h): of the known networks a scan found, the strongest; none found, none.
  {
    const WifiNetwork known[] = {{"home", "a"}, {"phone", "b"}};
    std::string ssid[] = {"cafe", "home", "phone", "home"};
    int rssi[] = {-40, -80, -60, -90};
    auto pick = [&](int n) { return wifi_pick(known, 2, n, [&](int i) { return ssid[i]; }, [&](int i) { return rssi[i]; }); };
    assert(pick(4) == 1 && pick(2) == 0 && pick(1) == -1 && pick(0) == -1);
    // The badge's fixed address: an iPhone's hotspot (14 addresses), an Android's, a big network; one too small.
    auto ip = [](int a, int b, int c, int d) { return (uint32_t)a << 24 | b << 16 | c << 8 | d; };
    assert(wifi_pin(ip(172, 20, 10, 2), ip(172, 20, 10, 1), ip(255, 255, 255, 240), 3) == ip(172, 20, 10, 11));
    assert(wifi_pin(ip(192, 168, 43, 17), ip(192, 168, 43, 1), ip(255, 255, 255, 0), 3) == ip(192, 168, 43, 131));
    assert(wifi_pin(ip(10, 0, 0, 5), ip(10, 0, 0, 6), ip(255, 255, 255, 252), 3) == ip(10, 0, 0, 5));
    assert(wifi_pin(ip(10, 0, 0, 5), ip(10, 0, 0, 1), 0, 3) == ip(10, 0, 0, 5));
    for (int bits : {8, 16, 23, 24, 28, 29})
      for (uint32_t seed = 0; seed < 0x10000; seed += 7) {
        const uint32_t mask = ~0u << (32 - bits), net = ip(10, 20, 30, 40) & mask, last = net | ~mask;
        for (uint32_t gateway : {net + 1, last - 1, (net | ~mask >> 1) + 1}) {
          const uint32_t pin = wifi_pin(net + 2, gateway, mask, seed);
          assert(pin > net && pin < last && pin != gateway && pin == wifi_pin(net + 3, gateway, mask, seed));  // whatever it was given
        }
      }
  }

  puts("pd.h, led.h, spectrum.h, fluid.h, mascot.h, badge.h and wifi_pick.h ok");
}
