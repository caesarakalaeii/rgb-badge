// The badge's own mode: one app at a time on the matrix (src/core/apps.h lists
// them) and a menu for choosing the app and the settings. In an app all
// three buttons are the app's; holding the middle one for BADGE_MENU_HOLD_S
// opens the menu. In the menu the top and bottom buttons move the cursor
// and the middle one chooses. No Arduino dependency: the badge
// (src/main.cpp), the browser simulator (sim/sim.cpp) and test/test_pd.cpp
// run the same code (docs/adr/0008).
#pragma once
#include "core/apps.h"
#include "core/badge_app.h"
#include "core/link.h"
#include "core/setup_screen.h"

// Memory for an app's state, from the platform. fast: internal RAM if it
// can be spared.
void *badge_alloc(size_t bytes, bool fast);
void badge_free(void *p);

// Brightness in quarters of each app's own: 4 is as tuned, 8 twice that,
// and nothing ever goes above LED_MAX_LEVEL.
constexpr int BADGE_LEVELS = 8, BADGE_TUNED = 4;
constexpr float BADGE_MENU_HOLD_S = 2.5f;  // the middle button held this long in an app opens the menu
constexpr float BADGE_MENU_HOLD_LONG_S = 5;  // in an app that has its own use for holding it
constexpr float BADGE_MENU_IDLE_S = 30;  // the menu closes after this long without a button
constexpr int BADGE_MAX_APPS = 32;       // room for best scores in the settings
static_assert(BADGE_APP_COUNT <= BADGE_MAX_APPS, "BadgeSettings::best has no room for more apps");

// What the platform keeps over a power cycle (src/core/settings_store.h).
// wifi: a BADGE_WIFI_* (docs/adr/0011, docs/adr/0017). meet: it may send and hear beacons (src/core/meet.h).
enum : uint8_t { BADGE_WIFI_OFF, BADGE_WIFI_JOIN, BADGE_WIFI_OWN };  // JOIN: a network it knows. OWN: the badge's own, which leaves no room for MEET
struct BadgeSettings {
  uint8_t app, brightness, sound, wifi;
  uint16_t best[BADGE_MAX_APPS];
  uint32_t hidden;  // bit i: the menu leaves out app i
  char name[BADGE_NAME_MAX + 1];
  uint8_t meet;
  BadgeLook look;
  uint8_t flip;  // upside down, the badge shows `link` as a QR code
  char link[QR_TEXT_MAX + 1];
};
constexpr BadgeSettings BADGE_DEFAULTS = {0, BADGE_TUNED, 1, 0, {}, 0, "UWU", 0, BADGE_DEFAULT_LOOK, 0, ""};

// The menu's lines: a heading for each group with its apps (by index), then
// the settings under their own heading.
enum : int8_t { BADGE_LINE_SHOW = -1, BADGE_LINE_PLAY = -2, BADGE_LINE_SET = -3, BADGE_LINE_LIGHT = -4, BADGE_LINE_SOUND = -5,
                BADGE_LINE_WIFI = -6, BADGE_LINE_MEET = -7, BADGE_LINE_SETUP = -8 };
constexpr int BADGE_LINES_MAX = BADGE_APP_COUNT + 8;
// Nine lines of BADGE_MENU_LINE LEDs fit from BADGE_MENU_TOP; the list scrolls
// to keep the cursor in the middle. Colours of LED_MAX_LEVEL at the tuned
// brightness, red, green, blue.
constexpr int BADGE_MENU_TOP = 1, BADGE_MENU_LINE = 7, BADGE_MENU_ROWS = 9;
constexpr uint8_t BADGE_GREY[3] = {5, 5, 5}, BADGE_LIME[3] = {9, 16, 0}, BADGE_AMBER[3] = {16, 7, 0},
                  BADGE_HEAD[3] = {7, 3, 0}, BADGE_RULE[3] = {2, 1, 0};

struct Badge {
  BadgeSettings set;
  bool menu, edit;  // the menu is open; its LIGHT line is being changed
  uint8_t sel;      // the menu line under the cursor
  uint8_t held;     // the buttons held at the last frame
  uint8_t swallow;  // buttons whose release is not the app's: they chose it in the menu
  float hold;       // seconds the middle button has been held in the app
  float idle;       // seconds without a button in the menu
  uint32_t seed;
  void *state;      // the running app's
  bool live;        // the app in set.app has been started
  Meet meet;        // the badges about, while set.meet
  bool setup;       // SETUP is open: no app runs, the matrix shows `screen`
  SetupScreen screen;
  uint8_t setup_down;  // the buttons pressed in SETUP since all were up
  bool setup_locked;   // SETUP takes no button until all are up
  bool setup_reset;    // top and bottom were pressed together: the platform forgets the networks and clears this
  QrCode link_qr;      // set.link, from the platform
  bool flipped;        // upside down: the matrix shows link_qr, and the app waits
  float turning;       // seconds the badge has been the other way round
};

inline float badge_menu_hold(const Badge &b) { return BADGE_APPS[b.set.app].holds_middle ? BADGE_MENU_HOLD_LONG_S : BADGE_MENU_HOLD_S; }
inline float badge_scale(const Badge &b) { return b.set.brightness / (float)BADGE_TUNED; }

inline int badge_lines(const Badge &b, int8_t lines[BADGE_LINES_MAX]) {
  int n = 0;
  for (int group = BADGE_SHOW; group <= BADGE_PLAY; group++) {
    const int heading = n++;
    lines[heading] = group == BADGE_SHOW ? BADGE_LINE_SHOW : BADGE_LINE_PLAY;
    for (int i = 0; i < BADGE_APP_COUNT; i++)
      if (BADGE_APPS[i].group == group && !(b.set.hidden >> i & 1)) lines[n++] = (int8_t)i;
    if (n == heading + 1) n = heading;  // all of the group is hidden
  }
  lines[n++] = BADGE_LINE_SET, lines[n++] = BADGE_LINE_LIGHT, lines[n++] = BADGE_LINE_SOUND, lines[n++] = BADGE_LINE_WIFI;
  lines[n++] = BADGE_LINE_MEET, lines[n++] = BADGE_LINE_SETUP;
  return n;
}

inline bool badge_heading(int8_t line) { return line <= BADGE_LINE_SHOW && line >= BADGE_LINE_SET; }

// The menu line of an app (an index) or a setting (BADGE_LINE_*).
inline uint8_t badge_line_of(const Badge &b, int8_t what) {
  int8_t lines[BADGE_LINES_MAX];
  int n = badge_lines(b, lines);
  for (int i = 0; i < n; i++)
    if (lines[i] == what) return (uint8_t)i;
  return 1;
}

// The index of the app with that name, -1 if there is none.
inline int badge_app_index(const char *name) {
  for (int i = 0; i < BADGE_APP_COUNT; i++)
    if (!strcmp(BADGE_APPS[i].name, name)) return i;
  return -1;
}

inline void badge_stop(Badge &b) {
  badge_free(b.state);
  badge_file_drop();
  b.state = nullptr, b.live = false;
}

// Starts the app in b.set.app on fresh, zeroed state. False if there is no memory for it.
inline bool badge_start(Badge &b) {
  badge_stop(b);
  const BadgeApp &app = BADGE_APPS[b.set.app];
  if (app.bytes) {
    if (!(b.state = badge_alloc(app.bytes, app.fast))) return false;
    memset(b.state, 0, app.bytes);
  }
  if (app.start) app.start(b.state, b.seed);
  return b.live = true;
}

// Starts with the settings in b.set, put right if the store held nonsense.
// False if there was no memory for the app: the menu is open then.
inline bool badge_begin(Badge &b, uint32_t seed) {
  if (b.set.app >= BADGE_APP_COUNT) b.set.app = BADGE_DEFAULTS.app;
  b.set.brightness = b.set.brightness < 1 ? 1 : b.set.brightness > BADGE_LEVELS ? BADGE_LEVELS : b.set.brightness;
  b.set.sound = b.set.sound != 0;
  if (b.set.wifi > BADGE_WIFI_OWN) b.set.wifi = BADGE_WIFI_OFF;
  b.set.meet = b.set.meet != 0;
  if (!badge_clean_name(b.set.name, b.set.name, sizeof b.set.name)) strcpy(b.set.name, BADGE_DEFAULT_NAME);
  meet_begin(b.meet);
  look_check(b.set.look);
  b.set.flip = b.set.flip != 0;
  b.setup = b.flipped = false;
  b.held = 0xFF, b.swallow = BADGE_MIDDLE;  // a button held at the start is no press, nor its release
  b.hold = b.idle = 0, b.edit = false, b.seed = seed;
  bool ok = badge_start(b);
  b.menu = !ok, b.sel = badge_line_of(b, (int8_t)b.set.app);
  return ok;
}

inline void badge_end(Badge &b) {
  badge_stop(b);
  b.setup = false;
}

inline void badge_setup_open(Badge &b) {
  badge_stop(b);
  b.menu = b.edit = false, b.setup = true;
  b.setup_down = 0, b.setup_locked = true, b.setup_reset = false;
  setup_begin(b.screen);
}

// Back to the app; the menu if there is no memory for it.
inline void badge_setup_close(Badge &b) {
  b.setup = false, b.swallow = b.held & BADGE_MIDDLE;
  b.menu = !badge_start(b), b.sel = badge_line_of(b, (int8_t)b.set.app);
}

// Switches to an app from outside the menu (the platform does, when a
// stream starts). False if there is no memory for it: the menu opens.
inline bool badge_choose(Badge &b, int app) {
  b.set.app = (uint8_t)app;
  b.edit = false, b.sel = badge_line_of(b, (int8_t)app);
  b.menu = !badge_start(b);
  return !b.menu;
}

// The menu's answer to the buttons pressed in this frame. at_hand: those held on the badge itself. SETUP
// needs one of them, or anyone on the network could open it and change the passwords.
inline void badge_menu(Badge &b, uint8_t pressed, uint8_t at_hand, float dt) {
  b.idle = pressed ? 0 : b.idle + dt;
  if (b.idle > BADGE_MENU_IDLE_S && b.live) {
    b.menu = b.edit = false;
    return;
  }
  int down = (pressed & BADGE_BOTTOM ? 1 : 0) - (pressed & BADGE_TOP ? 1 : 0);
  if (b.edit) {
    int level = b.set.brightness - down;  // the top button is brighter
    b.set.brightness = level < 1 ? 1 : level > BADGE_LEVELS ? BADGE_LEVELS : level;
    if (pressed & BADGE_MIDDLE) b.edit = false;
    return;
  }
  int8_t lines[BADGE_LINES_MAX];
  int n = badge_lines(b, lines);
  if (down)
    do b.sel = (uint8_t)((b.sel + down + n) % n);
    while (badge_heading(lines[b.sel]));
  if (!(pressed & BADGE_MIDDLE)) return;
  int8_t line = lines[b.sel];
  if (line == BADGE_LINE_LIGHT) {
    b.edit = true;
  } else if (line == BADGE_LINE_SOUND) {
    b.set.sound = !b.set.sound;
  } else if (line == BADGE_LINE_WIFI) {
    b.set.wifi = (b.set.wifi + 1) % (BADGE_WIFI_OWN + 1);
  } else if (line == BADGE_LINE_MEET) {
    if (b.set.wifi == BADGE_WIFI_OWN) return;
    b.set.meet = !b.set.meet;
    meet_begin(b.meet);
  } else if (line == BADGE_LINE_SETUP) {
    if (at_hand & BADGE_MIDDLE) badge_setup_open(b);
  } else if (line >= 0) {
    if (line != b.set.app || !b.live) {
      b.set.app = (uint8_t)line;
      if (!badge_start(b)) return;
    }
    b.menu = false;
  }
}

inline void badge_menu_draw(const Badge &b, BadgeGrb grb) {
  memset(grb, 0, sizeof(BadgeGrb));
  int8_t lines[BADGE_LINES_MAX];
  int n = badge_lines(b, lines), top = b.sel - BADGE_MENU_ROWS / 2;
  top = top > n - BADGE_MENU_ROWS ? n - BADGE_MENU_ROWS : top;
  top = top < 0 ? 0 : top;
  float light = badge_scale(b);
  uint8_t c[3];
  for (int row = 0; row < BADGE_MENU_ROWS && top + row < n; row++) {
    int8_t line = lines[top + row];
    int y = BADGE_MENU_TOP + row * BADGE_MENU_LINE;
    if (badge_heading(line)) {
      badge_colour(light, BADGE_HEAD, c);
      int x = badge_text(grb, 0, y, line == BADGE_LINE_SHOW ? "SHOW" : line == BADGE_LINE_PLAY ? "PLAY" : "SET", c);
      badge_colour(light, BADGE_RULE, c);
      for (x += 1; x < LED_W; x++) led_set(grb, x, y + 2, c);
      continue;
    }
    bool at = top + row == b.sel;
    badge_colour(light, at ? BADGE_LIME : BADGE_GREY, c);
    if (at) badge_text(grb, 0, y, ">", c);
    badge_text(grb, 4, y, line >= 0 ? BADGE_APPS[line].name : line == BADGE_LINE_LIGHT ? "LIGHT" : line == BADGE_LINE_SOUND ? "SOUND" : line == BADGE_LINE_WIFI ? "WIFI" : line == BADGE_LINE_MEET ? "MEET" : "SETUP", c);
    char level[2] = {(char)('0' + b.set.brightness), 0};
    static const char *const WIFI[] = {"OFF", "JOIN", "OWN"};
    const char *value = line == BADGE_LINE_LIGHT ? level : line == BADGE_LINE_SOUND ? (b.set.sound ? "ON" : "OFF")
                        : line == BADGE_LINE_WIFI ? WIFI[b.set.wifi] : line != BADGE_LINE_MEET ? ""
                        : b.set.wifi == BADGE_WIFI_OWN ? "-" : b.set.meet ? "ON" : "OFF";
    if (at && b.edit) badge_colour(light, BADGE_AMBER, c);
    badge_text(grb, LED_W - badge_text_width(value), y, value, c);  // flush right
  }
}

// Upside down or not. It takes a clear turn, held for a moment: while somebody scans the code the badge may lean.
constexpr float BADGE_FLIP_G = -0.7f, BADGE_FLIP_BACK_G = 0.3f, BADGE_FLIP_S = 0.5f;
inline void badge_flip(Badge &b, float down, float dt) {
  if (!b.set.flip || !b.link_qr.n || b.setup || BADGE_APPS[b.set.app].link) {  // the link apps' radio must not wait
    b.flipped = false, b.turning = 0;
    return;
  }
  const bool other = b.flipped ? down > BADGE_FLIP_BACK_G : down < BADGE_FLIP_G;
  b.turning = other ? b.turning + dt : 0;
  if (b.turning >= BADGE_FLIP_S) b.flipped = !b.flipped, b.turning = 0;
}

// One frame: the buttons, then the menu or the app, drawn into grb.
inline void badge_frame(Badge &b, const BadgeInput &in, BadgeGrb grb) {
  float dt = in.dt < 0.005f ? 0.005f : in.dt < 0.05f ? in.dt : 0.05f;  // also a NaN
  b.seed = b.seed * 1664525u + 1013904223u + in.seed;
  if (b.set.meet) {
    meet_tick(b.meet, in.acc, dt);
    const MeetEvent e = b.meet.event;
    if (e == MEET_HIGH_FIVE ? !b.set.look.five : !b.set.look.hello) b.meet.event = MEET_NONE;
  }
  const uint8_t buttons = in.buttons | (b.setup ? 0 : in.page_buttons);  // in SETUP only the badge's own count
  uint8_t pressed = buttons & ~b.held, released = b.held & ~buttons;
  b.held = buttons;
  if (b.setup) {  // a button closes it when it is let go: until then it may become top and bottom together
    constexpr uint8_t BOTH = BADGE_TOP | BADGE_BOTTOM;
    if (!buttons) {
      if (b.setup_down) return badge_setup_close(b);
      b.setup_locked = false;
    } else if (!b.setup_locked) {
      b.setup_down |= pressed;
      if ((b.setup_down & BOTH) == BOTH && (buttons & BOTH) == BOTH) b.setup_reset = b.setup_locked = true, b.setup_down = 0;
    }
    return setup_draw(b.screen, badge_scale(b), grb);
  }
  if (b.menu) {
    badge_menu(b, pressed, in.buttons, dt);
    if (!b.menu && buttons & BADGE_MIDDLE) b.swallow = BADGE_MIDDLE;
  } else {
    // A short middle press is the app's, on its release; a long one opens the menu.
    if (released & BADGE_MIDDLE && !(b.swallow & BADGE_MIDDLE)) pressed |= BADGE_MIDDLE;
    else pressed &= ~BADGE_MIDDLE;
    if (released & BADGE_MIDDLE) b.swallow = 0;
    b.hold = buttons & BADGE_MIDDLE ? b.hold + dt : 0;
    if (b.hold >= badge_menu_hold(b)) b.menu = true, b.edit = false, b.sel = badge_line_of(b, (int8_t)b.set.app), b.idle = b.hold = 0;
  }
  badge_flip(b, in.acc[1], dt);
  if (b.setup) {
    setup_draw(b.screen, badge_scale(b), grb);
  } else if (b.menu || !b.live) {
    badge_menu_draw(b, grb);
  } else if (b.flipped) {
    memset(grb, 0, sizeof(BadgeGrb));
    qr_draw(b.link_qr, (LED_H - qr_side(b.link_qr)) / 2, badge_scale(b), grb, true);
  } else {
    BadgeFrame f = {dt, {in.acc[0], in.acc[1], in.acc[2]}, {in.gyro[0], in.gyro[1], in.gyro[2]},
                    b.set.sound ? in.sound : nullptr, b.set.sound ? in.sound_n : 0, (uint8_t)(buttons & ~b.swallow),
                    pressed, badge_scale(b), &b.set.best[b.set.app], 0, in.picture,
                    b.set.name, b.set.meet ? &b.meet : nullptr, &b.set.look};
    if (in.link && BADGE_APPS[b.set.app].link) {
      f.link = in.link;
      link_tick(*f.link, BADGE_APPS[b.set.app].link, b.set.name, f.acc, f.pressed & BADGE_MIDDLE);
    }
    BADGE_APPS[b.set.app].frame(b.state, f, grb);
    int level = b.set.brightness + (f.light_step > 0) - (f.light_step < 0);
    b.set.brightness = level < 1 ? 1 : level > BADGE_LEVELS ? BADGE_LEVELS : level;
  }
  if (!b.menu && b.hold > 0.5f) {  // how much longer to hold for the menu, along the top row
    uint8_t c[3];
    badge_colour(badge_scale(b), BADGE_LIME, c);
    for (int x = 0; x < LED_W * b.hold / badge_menu_hold(b); x++) led_set(grb, x, 0, c);
  }
  // Whatever an app draws, no colour goes above LED_MAX_LEVEL: badge_max_amps() counts on it.
  for (int lane = 0; lane < LANES; lane++)
    for (int i = 0; i < LANE_LEDS * 3; i++)
      if (grb[lane][i] > LED_MAX_LEVEL) grb[lane][i] = LED_MAX_LEVEL;
}

// The most the badge's mode can add to the rail's current: every LED white at LED_MAX_LEVEL.
inline double badge_max_amps() { return LED_W * LED_H * 3 * LED_MAX_LEVEL * LED_MA_PER_COLOUR / 255 / 1000; }
