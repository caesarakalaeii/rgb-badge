// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_config test/test_config.cpp && /tmp/test_config
// Host check of what the settings page can do: src/core/config.h, net_config.h, look.h, and the
// name badge and kaomoji showing it. With arguments (key value ...) it applies them and prints the JSON.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "core/config.h"
#include "card.h"

void *badge_alloc(size_t bytes, bool) { return malloc(bytes); }
void badge_free(void *p) { free(p); }

static const char *NAMES[SAVER_BUILT_IN];
static ConfigScenes built_in = {NAMES, SAVER_BUILT_IN};
static BadgeSettings s = BADGE_DEFAULTS;
static NetConfig net;
static BadgeGrb grb;

static bool set(const char *key, const std::string &value) { return config_apply(s, net, built_in, key, value); }
static bool shows(const char *part) { return config_json(s, net, built_in, false).find(part) != std::string::npos; }

static void test_values() {
  assert(shows("\"name\":\"UWU\"") && shows("\"colour\":\"#75b54b\"") && shows("{\"on\":true,\"art\":\"logo\",\"text\":\"\"}"));
  assert(set("name", "bimsy") && shows("\"name\":\"BIMSY\"") && !set("name", "\n"));
  assert(set("colour", "#EB5d9d") && shows("\"colour\":\"#eb5d9d\""));
  for (const char *bad : {"", "eb5d9d", "#eb5d9", "#eb5d9g", "#eb5d9d0", "#-12345"}) assert(!set("colour", bad));
  assert(set("light", "8") && s.brightness == 8);
  for (const char *bad : {"0", "9", "", "-1", "1x", "0008"}) assert(!set("light", bad));
  assert(set("app", "SNAKE") && shows("\"app\":\"SNAKE\"") && !set("app", "NOPE"));
  assert(set("hidden", "SNAKE,JUMP") && shows("\"hidden\":[\"JUMP\",\"SNAKE\"]") && !set("hidden", "NOPE") && set("hidden", "") && !s.hidden);
  const char *link = "https://manuals.blinkyparts.com/de/k/blinkenrocket-mini/";
  assert(shows("\"flip\":false,\"link\":\"\"") && set("flip", "1") && set("link", link) && s.flip && !strcmp(s.link, link) && shows(link));
  for (const std::string &bad : {std::string("a b"), std::string("a\nb"), std::string("\xc3\xa4"), std::string(QR_TEXT_MAX + 1, 'x')}) assert(!set("link", bad));
  assert(!strcmp(s.link, link) && set("link", std::string(QR_TEXT_MAX, 'x')) && strlen(s.link) == QR_TEXT_MAX && set("link", "") && !*s.link);
  assert(shows("\"wifi\":0") && set("wifi", "2") && s.wifi == BADGE_WIFI_OWN && shows("\"wifi\":2") && !set("wifi", "3") && set("wifi", "0"));
  s.best[3] = 9;
  assert(!set("unknown", "1") && s.best[3] == 9 && set("scores", "reset") && !s.best[3]);
}

static void test_scenes() {
  assert(set("scenes", "1,logo,\n0,iron,\n1,,he/him <b>\n1,,\"\\\n") && s.look.scene_n == 3);
  assert(shows("\"scenes\":[{\"on\":true,\"art\":\"logo\",\"text\":\"\"},{\"on\":false,\"art\":\"iron\",\"text\":\"\"},{\"on\":true,\"art\":\"\",\"text\":\"HE/HIM <B>\"}]"));
  for (const char *bad : {"1", "1,logo", "1,nope,", "1,,a\n1,,a\n1,,a\n1,,a\n1,,a\n1,,a\n1,,a\n1,,a\n1,,a"}) {
    BadgeSettings keep = s;
    assert(!set("scenes", bad));
    s = keep;
  }
}

static void test_networks() {
  assert(set("network", "home \"x\"\nsecret12") && set("network", "cafe\n") && !set("network", "short\n1234567") && !set("network", "\nsecret12"));
  assert(shows("\"networks\":[\"home \\\"x\\\"\",\"cafe\"]") && !shows("secret12"));
  assert(set("network", "cafe\nnew-pass") && net.n == 2 && !strcmp(net.nets[1].pass, "new-pass"));
  assert(set("forget", "home \"x\"") && net.n == 1 && !strcmp(net.nets[0].ssid, "cafe") && set("forget", "unknown") && net.n == 1);
  for (int i = 0; i < NET_MAX - 1; i++) assert(set("network", "n" + std::to_string(i) + "\n"));
  assert(!set("network", "one-more\n") && net.n == NET_MAX);
  assert(set("network", std::string(32, 's') + "\n" + std::string(63, 'p')) == false);
  assert(set("forget", "n0") && set("network", std::string(32, 's') + "\n" + std::string(63, 'p')));
  assert(!set("network", std::string(33, 's') + "\n") && !set("ota", "short"));
  assert(shows("\"ota\":false") && set("ota", "one-secret") && shows("\"ota\":true") && !shows("one-secret"));
  for (const char *key : {"network", "forget", "ota", "stream"}) assert(config_needs_setup(key));
  for (const char *key : {"name", "scenes", "wifi", "app"}) assert(!config_needs_setup(key));
  assert(net_passwords_differ(net) && set("stream", "one-secret") && !net_passwords_differ(net));
}

static void test_apps() {
  auto play = [&](const BadgeApp &app, void *state, int frames, bool still) {
    for (int i = 0; i < frames; i++) {
      BadgeFrame f = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, (uint8_t)(still ? 0 : i % 97 == 96 ? BADGE_BOTTOM : 0), 1, nullptr, 0};
      f.name = s.name, f.look = &s.look;
      app.frame(state, f, grb);
    }
  };
  SaverApp *a = (SaverApp *)calloc(1, sizeof(SaverApp));
  APP_SAVER.start(a, 1);
  play(APP_SAVER, a, 1, true);
  assert(a->wedge[a->from][SAVER_WEDGES] == 0);  // it comes in out of the dark
  play(APP_SAVER, a, 30, true);
  assert(a->count == 2 && a->list[0].art == &SAVER_LOGO40C3 && !strcmp(a->list[1].lines[0], "HE/HIM <B>"));
  play(APP_SAVER, a, 2000, false);
  // The longest texts, each way in, and one scene alone; then none at all: only the name is left.
  assert(set("hold", "1") && set("scenes", "1,,ABCDEFGHIJKLMNOPQRSTUVWXYZ0\n1,,A B C D E F G H I J K L M N\n1,,MODEL_ CITIZENS\n1,,X"));
  play(APP_SAVER, a, 3000, false);
  assert(a->count == 4 && a->list[0].hold_s == 1 && !strcmp(a->list[2].lines[0], "MODEL_") && !strcmp(a->list[2].lines[1], "CITIZENS"));
  assert(set("scenes", "1,,ALONE"));
  play(APP_SAVER, a, 1000, false);
  assert(a->count == 1 && a->morph >= 0);
  assert(set("scenes", "0,,ALONE"));
  play(APP_SAVER, a, 600, false);
  int below = 0, name = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) (y < SAVER_TOP ? name : below) += led_pixel(grb, x, y)[1] > 0;
  assert(a->count == 0 && !below && name > 40);
  free(a);

  KaoApp *k = (KaoApp *)calloc(1, sizeof(KaoApp));
  APP_KAOMOJI.start(k, 1);
  assert(set("theme", "5") && set("face", "#0000ff") && set("extras", "#ff0000") && !set("theme", "6"));
  play(APP_KAOMOJI, k, 30, true);
  int red[2] = {}, blue[2] = {};  // of the name at the top, and of the face
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) red[y >= SAVER_TOP] += led_pixel(grb, x, y)[1], blue[y >= SAVER_TOP] += led_pixel(grb, x, y)[2];
  assert(k->theme == LOOK_OWN_THEME && blue[1] > 100 && !red[1] && red[0] > 100 && !blue[0]);
  // The middle button goes through all themes and comes back to the owner's colours; without any, they are left out.
  auto press = [&] {
    BadgeFrame f = {};
    uint16_t best = 0;
    f.dt = 1 / 60.0f, f.acc[1] = 1, f.light = 1, f.best = &best, f.look = &s.look, f.name = s.name, f.pressed = BADGE_MIDDLE;
    APP_KAOMOJI.frame(k, f, grb);
    return k->theme;
  };
  for (int i = 0; i < KAO_THEMES; i++) assert(press() == i);
  assert(press() == LOOK_OWN_THEME);
  assert(set("theme", "3") && press() == 4 && press() == 0);
  free(k);

  for (int v = 0; v < 256; v++) {
    uint8_t grey[3] = {(uint8_t)v, 0, (uint8_t)(v / 2)}, out[3];
    look_sixteenths(grey, out);
    assert(out[0] >= 47 && out[0] <= LOOK_WHITE);
  }
}

int main(int argc, char **argv) {
  for (int i = 0; i < SAVER_BUILT_IN; i++) NAMES[i] = SAVER_SCENES[i].name;
  if (argc > 1) {
    for (int i = 1; i + 1 < argc; i += 2)
      if (!set(argv[i], argv[i + 1])) return fprintf(stderr, "%s", argv[i]), 1;
    return puts(config_json(s, net, built_in, getenv("SETUP") != nullptr).c_str()), 0;
  }
  test_values(), test_scenes(), test_networks(), test_apps();
  puts("config.h ok");
}
