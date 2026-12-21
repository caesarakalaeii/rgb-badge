// A photo safari in a glowing night jungle. The badge is a camera window onto
// a world that goes all the way round: turn it to look round (the gyroscope),
// or hold top or bottom to pan left or right; the middle button snaps a photo.
// A photo scores for every animal in it, more the nearer the middle it is, the
// closer and the more of it shows; three times as much caught doing its thing
// (a hop, a wave, a loop), twice asleep. Six photos to a roll, then the total.
#pragma once
#include "badge_app.h"

constexpr int SAFARI_W = 240, SAFARI_H = 96;            // the world: once round, and half a screen taller than the screen
constexpr float SAFARI_PX_PER_DEG = SAFARI_W / 360.0f;  // so a screen is 60 degrees wide, as a camera's
constexpr float SAFARI_CAM_Y = 28;                      // the view's top row held level: it can look 28 rows up and 4 down
constexpr int SAFARI_HORIZON = 48;                      // sky above this row of the world, ground from it
constexpr int SAFARI_NEAR = 62;                         // animals on the ground with their feet above this row are far off: half the size
constexpr int SAFARI_FILM = 6, SAFARI_ANIMALS = 8;
constexpr float SAFARI_PAN = 70;                          // LEDs a second the buttons pan
constexpr float SAFARI_LEVEL_S = 3;                       // the view comes back level in about this long, as the gyroscope drifts
constexpr float SAFARI_STILL_DPS = 4, SAFARI_BIAS_S = 2;  // turning slower is taken for the gyroscope's rest offset, learnt this slowly
constexpr float SAFARI_REVIEW_S = 1.6f, SAFARI_FLASH_S = 0.15f, SAFARI_WAIT_S = 0.8f;  // a photo shows this long; the result ignores presses this long

// The world's colours (LED levels at LIGHT 1): night, so nearly all dark.
enum : uint8_t { SAFARI_DARK, SAFARI_STAR, SAFARI_TWINKLE, SAFARI_TWINKLE2, SAFARI_MOON, SAFARI_HILL, SAFARI_TREE, SAFARI_GRASS,
                 SAFARI_CYAN, SAFARI_PINK, SAFARI_WALL, SAFARI_WINDOW, SAFARI_COLOURS };
const uint8_t SAFARI_PALETTE[SAFARI_COLOURS][3] = {{0, 0, 0}, {1, 1, 2}, {2, 2, 3}, {2, 2, 3}, {7, 7, 3}, {0, 1, 2},
                                                   {0, 1, 1}, {0, 1, 0}, {0, 3, 3}, {3, 0, 3}, {1, 1, 1}, {5, 10, 0}};

// An animal's look: two pictures w by h, row by row. a is its body, b its shade,
// y its accent, p pink, k dark; W and w the upper and lower halves of the eyes
// (shut: body over dark).
struct SafariKind {
  uint8_t w, h, peek, hop;  // size; rows that show over the grass when it hides; how high it hops doing its thing (0: it waves)
  bool flies;               // in the sky, never far off, never hides or sleeps; its thing is a loop
  uint8_t body[3], shade[3], accent[3];
  const char *art[2];  // standing (a flier: wings up), and doing its thing (wings down)
};
enum : uint8_t { SAFARI_GOO, SAFARI_FOX, SAFARI_BUN, SAFARI_OWL, SAFARI_KINDS_N };
const SafariKind SAFARI_KINDS[SAFARI_KINDS_N] = {
    {10, 9, 6, 5, false, {4, 11, 0}, {1, 5, 0}, {10, 16, 6},  // a drop of the factory's lime goo
     {"....aa...."
      "...aaaa..."
      "..ayaaaa.."
      ".aaaaaaaa."
      ".aWWaaWWa."
      "aawkaawkaa"
      "aaaaaaaaaa"
      "aaabkkbaaa"
      ".aaaaaaaa.",
      "a...aa...a"
      "aa.aaaa.aa"
      ".aayaaaaa."
      ".aaaaaaaa."
      ".aWWaaWWa."
      ".awkaawka."
      ".aaaaaaaa."
      "..aakkaa.."
      "...aaaa..."}},
    {11, 10, 6, 0, false, {12, 4, 0}, {6, 1, 0}, {9, 8, 5},  // a fox, waving
     {"a.......a.."
      "aa.....aa.."
      "apa...apa.."
      "aaaaaaaaa.."
      "aWWaaaWWa.."
      "awkaaawka.."
      "ayyyayyya.."
      ".yyykyyy..."
      "..yyyyy...."
      "..b...b....",
      "a.......a.."
      "aa.....aa.a"
      "apa...apa.a"
      "aaaaaaaaa.a"
      "aWWaaaWWaaa"
      "awkaaawka.."
      "ayyyayyya.."
      ".yyykyyy..."
      "..yyyyy...."
      "..b...b...."}},
    {9, 11, 7, 8, false, {0, 7, 9}, {0, 3, 5}, {9, 9, 9},  // a long-eared hopper
     {".a.....a."
      ".ap...pa."
      ".ap...pa."
      ".aa...aa."
      ".aaaaaaa."
      "aWWaaaWWa"
      "awkaaawka"
      "aaaapaaaa"
      ".aaaaaaa."
      "..aaaaa.."
      ".bb...bb.",
      "a.......a"
      ".a.....a."
      ".ap...pa."
      "..a...a.."
      ".aaaaaaa."
      "aWWaaaWWa"
      "awkaaawka"
      "aaaapaaaa"
      ".aakkkaa."
      "..aaaaa.."
      "..b...b.."}},
    {11, 9, 9, 0, true, {9, 0, 9}, {4, 2, 9}, {11, 7, 0},  // a night bird
     {"a.........a"
      "aa.......aa"
      "aaa.bbb.aaa"
      "aaabbbbbaaa"
      ".abWWbWWba."
      "..bwkbwkb.."
      "..bbbybbb.."
      "...bbbbb..."
      "...y...y...",
      "..........."
      "....bbb...."
      "...bbbbb..."
      "..bWWbWWb.."
      ".abwkbwkba."
      "aaabbybbaaa"
      "aa.bbbbb.aa"
      "a...y.y...a"
      "..........."}},
};
const uint8_t SAFARI_BLACK[3] = {0, 0, 0};
const uint8_t SAFARI_WHO[SAFARI_ANIMALS] = {SAFARI_GOO, SAFARI_FOX, SAFARI_OWL, SAFARI_BUN, SAFARI_GOO, SAFARI_BUN, SAFARI_OWL, SAFARI_FOX};

enum : uint8_t { SAFARI_WALK, SAFARI_IDLE, SAFARI_ACT, SAFARI_SLEEP, SAFARI_HIDE };
struct SafariAnimal {
  float x, y;     // in the world: the middle of its feet
  float vx, to_y;  // walking: LEDs a second to the side (its facing), the row it heads for
  float t, left;  // seconds into what it does, and how long it does it
  float phase;    // its own offset for blinking and bobbing
  uint8_t kind, state;
};

enum : uint8_t { SAFARI_PLAY, SAFARI_REVIEW, SAFARI_RESULTS };
struct SafariApp {
  uint8_t bg[SAFARI_H][SAFARI_W];  // the world behind the animals, in SAFARI_PALETTE colours
  SafariAnimal animal[SAFARI_ANIMALS];
  float cam_x, cam_y;  // the view's top left in the world
  float pan;           // the buttons' panning, LEDs a second, eased
  float bias[2];       // the gyroscope's rest offset about x and y, as learnt
  float time, mode_t;  // seconds since start, and in this mode
  uint32_t rng;
  uint8_t mode, film;    // what shows; photos left in the roll
  uint16_t score, shot;  // the roll's points; the last photo's
  uint16_t top;          // the roll's best photo's points, and its animal as it was, for the result
  uint8_t top_kind, top_frame;
  bool top_shut, mid, new_best;  // ...; the middle button held last frame; the roll beat the best
};

inline uint32_t safari_rand(uint32_t &r) { return r ^= r << 13, r ^= r >> 17, r ^= r << 5; }
inline float safari_rnd(uint32_t &r, float lo, float hi) { return lo + (hi - lo) * (safari_rand(r) % 1024) / 1024.0f; }
inline float safari_wrap(float v, float w) { return (v = fmodf(v, w)) < 0 ? v + w : v; }
// A world column as seen from the view at column cx: -120 to 119.
inline int safari_screen_x(int wx, int cx) { return ((wx - cx) % SAFARI_W + SAFARI_W + SAFARI_W / 2) % SAFARI_W - SAFARI_W / 2; }

// The panorama, made once: the same place every time.
inline void safari_world(SafariApp &a) {
  uint32_t r = 2026;
  auto at = [&](int x, int y, uint8_t c) {
    if (y >= 0 && y < SAFARI_H) a.bg[y][(x % SAFARI_W + SAFARI_W) % SAFARI_W] = c;
  };
  memset(a.bg, SAFARI_DARK, sizeof a.bg);
  memset(a.bg[SAFARI_HORIZON], SAFARI_GRASS, SAFARI_W);
  for (int i = 0; i < 90; i++) at(safari_rand(r) % SAFARI_W, safari_rand(r) % (SAFARI_HORIZON - 8), SAFARI_STAR + safari_rand(r) % 3);
  for (int y = -4; y <= 4; y++)  // a crescent moon
    for (int x = -4; x <= 4; x++)
      if (x * x + y * y <= 17 && (x - 2) * (x - 2) + y * y > 11) at(30 + x, 12 + y, SAFARI_MOON);
  for (int x = 0; x < SAFARI_W; x++) {  // the hills' ridge, smooth all the way round
    float u = 6.2831853f * x / SAFARI_W;
    at(x, (int)(SAFARI_HORIZON - 6 + 3 * sinf(2 * u + 1) + 2 * sinf(5 * u) + 1.2f * sinf(11 * u + 2)), SAFARI_HILL);
  }
  for (int i = 0; i < 6; i++) {  // trees with glowing fruit, not in front of the factory
    int x0 = i * 34 + 180 + safari_rand(r) % 14, top = SAFARI_HORIZON - 9 - safari_rand(r) % 7, rx = 3 + safari_rand(r) % 3, ry = 2 + safari_rand(r) % 2;
    for (int y = top; y <= SAFARI_HORIZON; y++) at(x0, y, SAFARI_TREE);
    for (int y = -ry; y <= ry; y++)
      for (int x = -rx; x <= rx; x++)
        if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) at(x0 + x, top + y, SAFARI_TREE);
    for (int k = 0; k < 3; k++) at(x0 - rx + 1 + safari_rand(r) % (2 * rx - 1), top - ry + 1 + safari_rand(r) % (2 * ry - 1), i & 1 ? SAFARI_CYAN : SAFARI_PINK);
  }
  // The Bilu-Factory on the horizon: a sawtooth roof, a chimney, lime windows.
  for (int x = 0; x < 18; x++)
    for (int y = SAFARI_HORIZON - 9 - x % 6 / 2; y < SAFARI_HORIZON; y++) at(152 + x, y, SAFARI_WALL);
  for (int y = SAFARI_HORIZON - 17; y < SAFARI_HORIZON - 9; y++) at(166, y, SAFARI_WALL), at(167, y, SAFARI_WALL);
  at(166, SAFARI_HORIZON - 18, SAFARI_WINDOW);
  for (int w = 0; w < 3; w++)
    for (int k = 0; k < 4; k++) at(154 + 5 * w + k % 2, SAFARI_HORIZON - 6 + k / 2, SAFARI_WINDOW);
  for (int i = 0; i < 300; i++) {  // grass, taller nearer
    int x = safari_rand(r) % SAFARI_W, y = SAFARI_HORIZON + 1 + safari_rand(r) % (SAFARI_H - SAFARI_HORIZON - 1);
    at(x, y, SAFARI_GRASS), at(x, y - (y > 64), SAFARI_GRASS);
  }
  for (int i = 0; i < 10; i++) {  // glowing mushrooms
    int x = safari_rand(r) % SAFARI_W, y = SAFARI_HORIZON + 4 + safari_rand(r) % (SAFARI_H - SAFARI_HORIZON - 6);
    uint8_t c = i & 1 ? SAFARI_CYAN : SAFARI_PINK;
    at(x - 1, y, c), at(x, y, c), at(x + 1, y, c), at(x, y - 1, c), at(x, y + 1, SAFARI_WALL);
  }
}

// What an animal does next, and for how long: after anything else it walks on.
inline void safari_next(SafariApp &a, SafariAnimal &n) {
  const SafariKind &k = SAFARI_KINDS[n.kind];
  uint32_t r = safari_rand(a.rng) % 100;
  n.t = 0;
  if (n.state != SAFARI_WALK) {
    float speed = safari_rnd(a.rng, 4, 9) * (k.flies ? 2 : 1);
    n.state = SAFARI_WALK, n.left = safari_rnd(a.rng, 2, 5), n.vx = safari_rand(a.rng) & 1 ? speed : -speed;
    n.to_y = k.flies ? safari_rnd(a.rng, 8, 44) : safari_rnd(a.rng, SAFARI_HORIZON + 4, SAFARI_H - 8);
  } else if (r < 35)
    n.state = SAFARI_ACT, n.left = safari_rnd(a.rng, 1.5f, 2.5f);
  else if (r < 55 && !k.flies)
    n.state = SAFARI_SLEEP, n.left = safari_rnd(a.rng, 3, 6);
  else if (r < 75 && !k.flies)
    n.state = SAFARI_HIDE, n.left = safari_rnd(a.rng, 2, 4);
  else
    n.state = SAFARI_IDLE, n.left = safari_rnd(a.rng, 1, 2.5f);
}

inline void safari_step(SafariApp &a, float dt) {
  for (SafariAnimal &n : a.animal) {
    if ((n.t += dt) >= n.left) safari_next(a, n);
    if (n.state != SAFARI_WALK) continue;
    n.x = safari_wrap(n.x + n.vx * dt, SAFARI_W);
    n.y += fmaxf(-3 * dt, fminf(3 * dt, n.to_y - n.y));
  }
}

// How an animal shows now: where (the top left of what shows, in the world),
// which picture and how big.
struct SafariPose {
  int x, y, w, h, rows;  // as drawn; rows of it that show (fewer hiding in the grass)
  int scale, frame;      // scale 2: far off, every other LED of the picture
  bool flip, shut;
};
inline SafariPose safari_pose(const SafariAnimal &n) {
  const SafariKind &k = SAFARI_KINDS[n.kind];
  SafariPose p = {};
  p.scale = !k.flies && n.y < SAFARI_NEAR ? 2 : 1;
  p.w = (k.w + p.scale - 1) / p.scale, p.h = p.rows = (k.h + p.scale - 1) / p.scale;
  p.flip = n.vx < 0;
  float x = n.x, y = n.y;
  if (k.flies) p.frame = (int)(n.t * 6) & 1, y += 1.5f * sinf(3 * n.t + n.phase);  // flapping and bobbing
  if (n.state == SAFARI_WALK && !k.flies) y -= (int)(n.t * 6) & 1;
  if (n.state == SAFARI_ACT) {
    if (k.flies) {
      float u = 4.2f * n.t;
      x += 6 * sinf(u), y += 6 * (cosf(u) - 1), p.frame = (int)(n.t * 10) & 1;
    } else if (k.hop) {
      float up = fabsf(sinf(6.3f * n.t));
      y -= k.hop * up, p.frame = up > 0.3f;
    } else
      p.frame = (int)(n.t * 5) & 1;
  }
  if (n.state == SAFARI_HIDE) {  // ducks into the grass and comes up again at the end
    int peek = (k.peek + p.scale - 1) / p.scale;
    p.rows = (int)fmaxf(peek, p.h - 30 * fminf(n.t, n.left - n.t));
  }
  p.shut = n.state == SAFARI_SLEEP || fmodf(n.t + n.phase, 3.3f) < 0.12f;  // asleep, or blinking
  p.x = (int)floorf(x + 0.5f) - p.w / 2, p.y = (int)floorf(y + 0.5f) - p.rows;
  return p;
}

inline int safari_cam_x(const SafariApp &a) { return (int)floorf(a.cam_x + 0.5f) % SAFARI_W; }
inline int safari_cam_y(const SafariApp &a) { return (int)floorf(a.cam_y + 0.5f); }

// What a photo of the view now scores, and the animal that earned the most of it (-1: none).
struct SafariShot {
  int points, who;
  SafariPose pose;
};
inline SafariShot safari_score(const SafariApp &a) {
  SafariShot s = {0, -1, {}};
  int most = 0;
  for (int i = 0; i < SAFARI_ANIMALS; i++) {
    const SafariAnimal &n = a.animal[i];
    SafariPose p = safari_pose(n);
    int x = safari_screen_x(p.x, safari_cam_x(a)), y = p.y - safari_cam_y(a);
    int shows = (int)fmaxf(0, fminf(x + p.w, LED_W) - fmaxf(x, 0)) * (int)fmaxf(0, fminf(y + p.rows, LED_H) - fmaxf(y, 0));
    if (!shows) continue;
    float dx = x + p.w / 2.0f - LED_W / 2.0f, dy = y + p.rows / 2.0f - LED_H / 2.0f;
    float centred = fmaxf(0, 1 - sqrtf(dx * dx + dy * dy) / 24), doing = n.state == SAFARI_ACT ? 3 : n.state == SAFARI_SLEEP ? 2 : 1;
    int points = (int)(40.0f * shows / (p.w * p.h) * (p.scale > 1 ? 0.3f : 1) * doing * (0.25f + 0.75f * centred) + 0.5f);
    s.points += points;
    if (points > most) most = points, s.who = i, s.pose = p;
  }
  return s;
}

inline void safari_round(SafariApp &a) {
  a.mode = SAFARI_PLAY, a.mode_t = 0, a.film = SAFARI_FILM, a.score = a.shot = a.top = 0, a.new_best = false;
  a.cam_y = SAFARI_CAM_Y;
  for (int i = 0; i < SAFARI_ANIMALS; i++) {
    SafariAnimal &n = a.animal[i];
    n.kind = SAFARI_WHO[i], n.state = SAFARI_IDLE, n.phase = safari_rnd(a.rng, 0, 3);
    n.x = i * SAFARI_W / SAFARI_ANIMALS + safari_rnd(a.rng, 0, 20);
    n.y = SAFARI_KINDS[n.kind].flies ? safari_rnd(a.rng, 10, 40) : safari_rnd(a.rng, SAFARI_HORIZON + 4, SAFARI_H - 8);
    safari_next(a, n);
  }
}

inline void safari_app_start(void *state, uint32_t seed) {
  SafariApp &a = *(SafariApp *)state;
  a.rng = seed | 1;
  safari_world(a);
  safari_round(a);
}

// The view follows the turning: about y (the back towards the right) to the side,
// about x (the back towards the sky) up; the buttons pan to the side.
inline void safari_look(SafariApp &a, const BadgeFrame &f) {
  float turn[2];
  for (int i = 0; i < 2; i++) {
    turn[i] = f.gyro[i] - a.bias[i];
    if (fabsf(turn[i]) < SAFARI_STILL_DPS) a.bias[i] += turn[i] * f.dt / SAFARI_BIAS_S;
  }
  float want = (f.held & BADGE_BOTTOM ? SAFARI_PAN : 0) - (f.held & BADGE_TOP ? SAFARI_PAN : 0);
  a.pan += (want - a.pan) * fminf(1, f.dt / 0.12f);
  a.cam_x = safari_wrap(a.cam_x + (turn[1] * SAFARI_PX_PER_DEG + a.pan) * f.dt, SAFARI_W);
  a.cam_y -= turn[0] * SAFARI_PX_PER_DEG * f.dt;
  a.cam_y += (SAFARI_CAM_Y - a.cam_y) * fminf(1, f.dt / SAFARI_LEVEL_S);
  a.cam_y = fmaxf(0, fminf(SAFARI_H - LED_H, a.cam_y));
}

inline void safari_fill(BadgeGrb grb, int x0, int y0, int w, int h, const uint8_t rgb[3]) {
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++)
      if (x >= 0 && x < LED_W && y >= 0 && y < LED_H) led_set(grb, x, y, rgb);
}

// Text on a dark box, so the world behind does not muddle it; x < 0 centres it.
inline void safari_label(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3], float light) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  if (x < 0) x = (LED_W - badge_text_width(s)) / 2;
  safari_fill(grb, x - 1, y - 1, badge_text_width(s) + 2, 7, SAFARI_BLACK);
  badge_text(grb, x, y, s, c);
}

// An animal's picture with its top left at (x, y) on the screen, each LED of it zoom by zoom.
inline void safari_sprite(BadgeGrb grb, const SafariKind &k, const SafariPose &p, int x, int y, int zoom, float light) {
  static const uint8_t PINK[3] = {10, 2, 5}, WHITE[3] = {11, 11, 11};
  uint8_t body[3], shade[3], accent[3], pink[3], white[3];
  badge_colour(light, k.body, body), badge_colour(light, k.shade, shade), badge_colour(light, k.accent, accent);
  badge_colour(light, PINK, pink), badge_colour(light, WHITE, white);
  const char *art = k.art[p.frame];
  for (int r = 0; r < p.rows * zoom; r++)
    for (int c = 0; c < p.w * zoom; c++) {
      int sx = x + c, sy = y + r, ac = c / zoom * p.scale;
      if (sx < 0 || sx >= LED_W || sy < 0 || sy >= LED_H) continue;
      const uint8_t *rgb;
      switch (art[r / zoom * p.scale * k.w + (p.flip ? k.w - 1 - ac : ac)]) {
        case 'a': rgb = body; break;
        case 'b': rgb = shade; break;
        case 'y': rgb = accent; break;
        case 'p': rgb = pink; break;
        case 'W': rgb = p.shut ? body : white; break;
        case 'w': rgb = p.shut ? SAFARI_BLACK : white; break;
        case 'k': rgb = SAFARI_BLACK; break;
        default: continue;
      }
      led_set(grb, sx, sy, rgb);
    }
}

// The view: the world, then the animals, far ones first.
inline void safari_scene(const SafariApp &a, float light, BadgeGrb grb) {
  static const uint8_t ZZZ[3] = {3, 4, 10}, BUSH[3] = {1, 4, 0};
  uint8_t pal[SAFARI_COLOURS][3], z[3], bush[3];
  for (int i = 0; i < SAFARI_COLOURS; i++) badge_colour(light, SAFARI_PALETTE[i], pal[i]);
  for (int i = 0; i < 2; i++) {  // twinkling stars
    uint8_t v = (uint8_t)(2.5f + 2 * sinf(2.3f * a.time + 3 * i)), tw[3] = {v, v, (uint8_t)(v + 1)};
    badge_colour(light, tw, pal[SAFARI_TWINKLE + i]);
  }
  badge_colour(light, ZZZ, z), badge_colour(light, BUSH, bush);
  int cx = safari_cam_x(a), cy = safari_cam_y(a);
  for (int y = 0; y < LED_H; y++)
    for (int x = 0, wx = cx; x < LED_W; x++, wx = wx + 1 < SAFARI_W ? wx + 1 : 0) led_set(grb, x, y, pal[a.bg[cy + y][wx]]);
  int order[SAFARI_ANIMALS];
  auto depth = [&](int i) { return SAFARI_KINDS[a.animal[i].kind].flies ? 999 : a.animal[i].y; };
  for (int i = 0; i < SAFARI_ANIMALS; i++) {
    int j = i;
    for (; j > 0 && depth(order[j - 1]) > depth(i); j--) order[j] = order[j - 1];
    order[j] = i;
  }
  for (int i : order) {
    const SafariAnimal &n = a.animal[i];
    SafariPose p = safari_pose(n);
    int x = safari_screen_x(p.x, cx), y = p.y - cy;
    if (x + p.w < 0 || x > LED_W) continue;
    safari_sprite(grb, SAFARI_KINDS[n.kind], p, x, y, 1, light);
    if (n.state == SAFARI_HIDE) {  // the bush it hides in, up to its eyes
      safari_fill(grb, x - 1, y + p.rows, p.w + 2, 2, bush);
      safari_fill(grb, x - 1, y + p.rows - 2, 1, 2, bush), safari_fill(grb, x + p.w, y + p.rows - 2, 1, 2, bush);
    }
    if (n.state == SAFARI_SLEEP && p.scale == 1) badge_text(grb, x + p.w - 1, y - 5 - (int)(2 * fmodf(n.t, 1.5f)), "Z", z);
  }
}

// n in decimal after `before` (no snprintf: it makes the simulator's WebAssembly need an import).
inline void safari_number(char *s, const char *before, unsigned n) {
  char d[8];
  int k = 0;
  do d[k++] = '0' + n % 10;
  while (n /= 10);
  while (*before) *s++ = *before++;
  while (k) *s++ = d[--k];
  *s = 0;
}

inline void safari_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t LIME[3] = {6, 12, 0}, GREY[3] = {4, 4, 4}, WHITE[3] = {9, 9, 9}, FAINT[3] = {2, 2, 2}, USED[3] = {1, 1, 1};
  SafariApp &a = *(SafariApp *)state;
  bool snap = (f.held & BADGE_MIDDLE) && !a.mid;
  a.mid = f.held & BADGE_MIDDLE;
  a.time += f.dt, a.mode_t += f.dt;
  char s[12];
  uint8_t c[3];

  if (a.mode == SAFARI_RESULTS) {
    if (a.mode_t > SAFARI_WAIT_S && (snap || f.pressed & (BADGE_TOP | BADGE_BOTTOM))) safari_round(a);
  } else if (a.mode == SAFARI_REVIEW) {
    if (a.mode_t >= SAFARI_REVIEW_S) {
      a.mode = a.film ? SAFARI_PLAY : SAFARI_RESULTS, a.mode_t = 0;
      if (!a.film && (a.new_best = a.score > *f.best)) *f.best = a.score;
    }
  } else if (snap) {  // the photo is the view as last drawn
    SafariShot shot = safari_score(a);
    a.film--, a.shot = shot.points, a.score += shot.points, a.mode = SAFARI_REVIEW, a.mode_t = 0;
    if (shot.who >= 0 && shot.points > a.top)
      a.top = shot.points, a.top_kind = a.animal[shot.who].kind, a.top_frame = shot.pose.frame, a.top_shut = shot.pose.shut;
  } else {
    safari_look(a, f);
    safari_step(a, f.dt);
  }

  if (a.mode == SAFARI_RESULTS) {  // the roll's total, the best, and the best photo's animal, big
    memset(grb, 0, sizeof(BadgeGrb));
    safari_label(grb, -1, 2, "TOTAL", LIME, f.light);
    safari_number(s, "", a.score);
    safari_label(grb, -1, 9, s, WHITE, f.light);
    safari_label(grb, -1, 18, a.new_best && fmodf(a.mode_t, 0.8f) < 0.5f ? "NEW" : "BEST", a.new_best ? LIME : GREY, f.light);
    safari_number(s, "", *f.best);
    safari_label(grb, -1, 25, s, a.new_best ? LIME : GREY, f.light);
    if (a.top) {
      const SafariKind &k = SAFARI_KINDS[a.top_kind];
      SafariPose p = {0, 0, k.w, k.h, k.h, 1, a.top_frame, false, a.top_shut};
      safari_sprite(grb, k, p, (LED_W - 2 * k.w) / 2, 62 - 2 * k.h, 2, f.light);
    }
    return;
  }

  safari_scene(a, f.light, grb);
  if (a.mode == SAFARI_PLAY) {  // the viewfinder's corners round the middle, the points, the film left
    badge_colour(f.light, FAINT, c);
    for (int i = 0; i < 4; i++) {
      int x = i & 1 ? 29 : 10, y = i & 2 ? 43 : 20, dx = i & 1 ? -1 : 1, dy = i & 2 ? -1 : 1;
      for (int k = 0; k < 3; k++) led_set(grb, x + dx * k, y, c), led_set(grb, x, y + dy * k, c);
    }
    safari_number(s, "", a.score);
    safari_label(grb, 1, 1, s, LIME, f.light);
    safari_fill(grb, LED_W - 2 * SAFARI_FILM - 1, 0, 2 * SAFARI_FILM + 1, 4, SAFARI_BLACK);
    for (int i = 0; i < SAFARI_FILM; i++) {
      badge_colour(f.light, i < a.film ? WHITE : USED, c);
      safari_fill(grb, LED_W - 2 - 2 * i, 1, 1, 2, c);
    }
    return;
  }
  // The photo: a frame round it, what it was worth, and the flash fading.
  badge_colour(f.light, GREY, c);
  safari_fill(grb, 0, 0, LED_W, 1, c), safari_fill(grb, 0, LED_H - 1, LED_W, 1, c);
  safari_fill(grb, 0, 0, 1, LED_H, c), safari_fill(grb, LED_W - 1, 0, 1, LED_H, c);
  safari_label(grb, -1, 3, a.shot >= 80 ? "WOW!" : a.shot >= 40 ? "NICE" : a.shot >= 15 ? "OK" : a.shot ? "MEH" : "MISS", WHITE, f.light);
  safari_number(s, "+", a.shot);
  safari_label(grb, -1, 56, s, LIME, f.light);
  float flash = 1 - a.mode_t / SAFARI_FLASH_S;
  if (flash > 0) {
    int v = (int)fminf(LED_MAX_LEVEL, 6 * f.light * flash + 0.5f);
    for (uint8_t *b = grb[0]; b < grb[0] + sizeof(BadgeGrb); b++) *b = *b > v ? *b : v;
  }
}

constexpr BadgeApp APP_SAFARI = {"SAFARI", BADGE_PLAY, sizeof(SafariApp), true, safari_app_start, safari_app_frame};
