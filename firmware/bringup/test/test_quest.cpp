// g++ -std=c++17 -O2 -Isrc -o /tmp/test_quest test/test_quest.cpp && /tmp/test_quest
// The platformer's rules on the host: running and jumping, walls, catwalks,
// belts, sludge and pits, drops, stomping or meeting foes, lives, the exit,
// the best, and that every hall's exit can be reached.
#include <assert.h>
#include <stdio.h>
#include <map>
#include <tuple>
#include <vector>
#include "badge_app.h"
#include "app_quest.h"

static QuestApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float acc[3] = {-1, 0, 0};  // held sideways, its top edge to the left
constexpr float DT = 1 / 60.0f;

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = {DT, {acc[0], acc[1], acc[2]}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0, nullptr};
  quest_app_frame(&a, f, grb);
}
static void run(int n, uint8_t held = 0) {
  for (int i = 0; i < n; i++) step(held);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
// A game on a hall of our own: 10 rows of 32 columns.
static void hall(const char *const rows[QUEST_ROWS]) {
  a = {};
  a.lives = QUEST_LIVES, a.screen = QUEST_PLAY;
  quest_load(a, rows);
}
static const char *const FLAT[QUEST_ROWS] = {
    "................................", "................................", "................................",
    "................................", "................................", "................................",
    "................................", ".@..............................", "################################",
    "################################"};

// Whether the exit can be reached from s with the physics alone (foes left out): from every place
// it stands, it tries walking and jumps of a few lengths each way, and goes on from where it lands.
static bool reachable(const QuestApp &s) {
  std::map<std::tuple<int, int, int>, bool> seen;
  std::vector<QuestApp> todo{s};
  while (!todo.empty()) {
    QuestApp b = todo.back();
    todo.pop_back();
    for (int dir = -1; dir <= 1; dir++)
      for (int hold : {0, 4, 12, 40}) {
        QuestApp c = b;
        for (int i = 0; i < 200 && !c.dead && !c.won; i++) {  // walking: 8 frames, then on until it stands
          quest_hero(c, DT, hold == 0 && i >= 8 ? 0 : dir, hold && i == 0, i < hold);
          if (c.ground && i >= (hold ? 2 : 8)) break;
        }
        if (c.won) return true;
        if (c.dead || !c.ground) continue;
        auto key = std::make_tuple((int)lroundf(c.x * 4), (int)lroundf(c.y), (int)lroundf(c.vx / 3));
        if (seen.emplace(key, true).second) todo.push_back(c);
      }
  }
  return false;
}

int main() {
  // Every hall: rows of one length that fits, one start, an exit, only known tiles, the top row free.
  for (const QuestLevel &l : QUEST_LEVEL) {
    int len = (int)strlen(l.rows[0]), starts = 0, exits = 0;
    assert(len >= 16 && len <= QUEST_COLS);
    for (const char *row : l.rows) {
      assert((int)strlen(row) == len);
      for (const char *t = row; *t; t++) {
        assert(strchr(".#=-<>Vocs E@", *t) && *t != ' ');
        starts += *t == '@', exits += *t == 'E';
      }
    }
    assert(starts == 1 && exits >= 2 && !strpbrk(l.rows[0], "#=-<>V"));
  }

  // The start screen: top switches tilt; the middle button starts a game with three lives.
  a = {};
  step();
  assert(a.screen == QUEST_TITLE && !a.tilt && peak() > 0);
  run(60);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.tilt);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(!a.tilt);
  step(BADGE_MIDDLE);
  assert(a.screen == QUEST_PLAY && a.level == 0 && a.lives == QUEST_LIVES && a.score == 0 && a.ground);

  // Bottom runs right up to full speed, top left; let go, it stops.
  hall(FLAT);
  float x0 = a.x;
  run(60, BADGE_BOTTOM);
  assert(a.vx > QUEST_RUN - 0.01f && a.x > x0 + 4 && a.facing > 0);
  run(30);
  assert(a.vx == 0 && a.ground);
  x0 = a.x;
  run(30, BADGE_TOP);
  assert(a.x < x0 && a.facing < 0);
  // A jump goes the moment the button goes down; held, it goes higher than tapped.
  hall(FLAT);
  step(BADGE_MIDDLE);
  assert(!a.ground && a.vy < 0);
  float top = 9;
  for (int i = 0; i < 60; i++) step(BADGE_MIDDLE), top = fminf(top, a.y);
  float high = 8 - top;
  assert(a.ground && high > 3 && high < 3.5f);
  run(5);
  step(BADGE_MIDDLE), top = 9;
  for (int i = 0; i < 60; i++) step(), top = fminf(top, a.y);
  assert(8 - top > 1 && 8 - top < 1.5f);
  // Held down it jumps only once; a press just before landing still jumps.
  run(60, BADGE_MIDDLE);
  assert(a.ground);
  for (int i = 0; i < 60 && !a.ground; i++) step();
  step(BADGE_MIDDLE);
  for (int i = 0; i < 80 && !(a.vy > 0 && a.y > 7.7f); i++) step(BADGE_MIDDLE);
  step(), step(BADGE_MIDDLE);
  for (int i = 0; i < 10 && a.vy >= 0; i++) step(BADGE_MIDDLE);
  assert(a.vy < 0);

  // A wall stops it; a catwalk it jumps up through and stands on.
  static const char *const WALL[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "....------......................", ".@......#.......................", "################################",
      "################################"};
  hall(WALL);
  run(90, BADGE_BOTTOM);
  assert(fabsf(a.x - (8 - QUEST_HALF)) < 0.01f && a.ground);
  run(30), a.x = 5;
  step(BADGE_MIDDLE);
  run(60, BADGE_MIDDLE);
  assert(a.ground && a.y == 6);
  // A belt carries it.
  static const char *const BELT[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "................................", ".@..............................", "#>>>>>>>>>>>>>>>###############",
      "################################"};
  hall(BELT);
  x0 = a.x;
  run(60);
  assert(fabsf(a.x - x0 - QUEST_BELT) < 0.1f);

  // A drop is ten points and gone; the thirtieth is a life more.
  static const char *const DROPS[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "................................", ".@.o.o..........................", "################################",
      "################################"};
  hall(DROPS);
  a.drops = QUEST_UP - 2;
  run(40, BADGE_BOTTOM);
  assert(a.score == 20 && a.map[7][3] == '.' && a.map[7][5] == '.' && a.lives == QUEST_LIVES + 1);

  // Sludge and pits cost a life; the hall starts again, and with the last life the game is over.
  static const char *const VAT[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "................................", ".@..............................", "####VVV####.....################",
      "###########.....################"};
  hall(VAT);
  run(60, BADGE_BOTTOM);
  assert(a.dead && a.x < 7);
  run(80);
  assert(!a.dead && a.lives == QUEST_LIVES - 1 && a.screen == QUEST_PLAY);
  hall(VAT);
  a.x = 9, a.lives = 1, a.score = 70, best = 30;
  run(60, BADGE_BOTTOM);
  assert(a.dead && a.y > 8);
  run(80);
  assert(a.screen == QUEST_OVER && best == 70 && a.record);
  run(60);
  step(BADGE_MIDDLE);
  assert(a.screen == QUEST_PLAY && a.score == 0 && a.lives == QUEST_LIVES);

  // A bot rolls to and fro on its floor; met from the side it costs a life, from above it is stomped.
  static const char *const FOES[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "...................s............", ".@.......c..#...................", "################################",
      "################################"};
  hall(FOES);  // the map is read row by row: the spark first
  QuestFoe &spark = a.foe[0], &bot = a.foe[1];
  assert(a.foes == 2 && spark.kind == QUEST_SPARK && bot.kind == QUEST_BOT_FOE);
  float lo = 99, hi = 0;
  for (int i = 0; i < 900; i++) quest_foes(a, DT), lo = fminf(lo, bot.x), hi = fmaxf(hi, bot.x);
  assert(lo > 0.4f && lo < 0.6f && hi > 11.4f && hi < 11.6f);  // between the hall's end and the wall
  hall(FOES);
  run(120, BADGE_BOTTOM);
  assert(a.dead && a.lives == QUEST_LIVES);
  hall(FOES);
  a.x = 9.5f, a.y = 4, a.ground = false;
  bot.x = 9.5f;
  for (int i = 0; i < 30 && !bot.gone; i++) step();
  assert(bot.gone && !a.dead && a.vy < 0 && a.score == 50);
  // A spark too.
  a.x = spark.x, a.y = spark.y - 2, a.vy = 0, a.ground = false;
  for (int i = 0; i < 30 && !spark.gone; i++) a.x = spark.x, step();
  assert(spark.gone && !a.dead && a.score == 100);

  // The exit ends the hall with 200 points, and the next one starts; after the last, the first again.
  static const char *const EXIT[QUEST_ROWS] = {
      "................................", "................................", "................................",
      "................................", "................................", "................................",
      "......E.........................", ".@....E.........................", "################################",
      "################################"};
  hall(EXIT);
  a.level = QUEST_LEVELS - 1;
  run(60, BADGE_BOTTOM);
  assert(a.screen == QUEST_CLEAR && a.score == 200);
  run(150);
  assert(a.screen == QUEST_PLAY && a.level == 0 && a.len == (int)strlen(QUEST_LEVEL[0].rows[0]));

  // Tilt on: leaning right runs right, upright stands.
  a = {};
  run(60);
  step(BADGE_TOP, BADGE_TOP), step(BADGE_MIDDLE);
  assert(a.tilt && a.screen == QUEST_PLAY);
  quest_load(a, FLAT);
  run(20);
  assert(a.vx == 0);
  acc[0] = -cosf(0.4f), acc[1] = sinf(0.4f);
  run(60);
  assert(a.vx > QUEST_RUN * 0.9f);
  acc[0] = -1, acc[1] = 0;

  // Every hall's exit can be reached.
  for (int l = 0; l < QUEST_LEVELS; l++) {
    QuestApp s = {};
    quest_load(s, QUEST_LEVEL[l].rows);
    assert(reachable(s));
  }

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  a = {};
  run(60);
  for (int i = 0; i < 4000; i++) {
    step((i % 300 < 200 ? BADGE_BOTTOM : BADGE_TOP) | (i % 37 < 10 ? BADGE_MIDDLE : 0));
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_quest.h ok");
}
