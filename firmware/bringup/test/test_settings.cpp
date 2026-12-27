// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_settings test/test_settings.cpp && /tmp/test_settings
// Host check of src/core/settings_store.h and src/core/net_config.h.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "core/net_config.h"
#include "core/settings_store.h"
#include "card.h"

void *badge_alloc(size_t bytes, bool) { return malloc(bytes); }
void badge_free(void *p) { free(p); }

struct FakeStore {
  std::map<std::string, std::string> data;
  int writes = 0;
  bool full = false;
  size_t put(const char *key, const void *value, size_t n) {
    assert(strlen(key) < SETTINGS_KEY_SIZE);
    if (full) return 0;
    data[key] = std::string((const char *)value, n), writes++;
    return n;
  }
  bool isKey(const char *key) { return data.count(key); }
  size_t getBytes(const char *key, void *out, size_t n) {
    if (!isKey(key) || data[key].size() > n) return 0;
    memcpy(out, data[key].data(), data[key].size());
    return data[key].size();
  }
  size_t getString(const char *key, char *out, size_t n) { return getBytes(key, out, n); }
  uint8_t getUChar(const char *key, uint8_t v) { return getBytes(key, &v, sizeof v), v; }
  uint16_t getUShort(const char *key, uint16_t v) { return getBytes(key, &v, sizeof v), v; }
  size_t putString(const char *key, const char *v) { return put(key, v, strlen(v) + 1); }
  size_t putBytes(const char *key, const void *v, size_t n) { return put(key, v, n); }
  size_t putUChar(const char *key, uint8_t v) { return put(key, &v, sizeof v); }
  size_t putUShort(const char *key, uint16_t v) { return put(key, &v, sizeof v); }
};

int main() {
  const int SNAKE = badge_app_index("SNAKE"), JUMP = badge_app_index("JUMP");
  assert(SNAKE >= 0 && JUMP >= 0);

  FakeStore fresh;
  BadgeSettings set = settings_load(fresh);
  assert(!memcmp(&set, &BADGE_DEFAULTS, sizeof set) && fresh.writes == 0);

  BadgeSettings was = set;
  set.app = SNAKE, set.brightness = 7, set.sound = 0, set.wifi = 1, set.best[JUMP] = 300, set.meet = 1, strcpy(set.name, "BIMS"), set.hidden = 1u << JUMP, set.look.theme = 3;
  assert(settings_save(fresh, set, was) && fresh.writes == 9);
  assert(settings_save(fresh, set, set) && fresh.writes == 9);
  BadgeSettings back = settings_load(fresh);
  assert(!memcmp(&back, &set, sizeof set));
  assert(fresh.getUShort("best.JUMP", 0) == 300);

  was = set, set.flip = 1, strcpy(set.link, "https://example.org/");
  assert(settings_save(fresh, set, was) && fresh.writes == 11);
  back = settings_load(fresh);
  assert(back.flip && !strcmp(back.link, set.link));
  was = set, set.link[0] = 0;
  assert(settings_save(fresh, set, was) && !*settings_load(fresh).link);

  fresh.putString("app", "GONE"), fresh.putUShort("best.GONE", 9);
  assert(settings_load(fresh).app == BADGE_DEFAULTS.app && fresh.getUShort("best.GONE", 0) == 9);

  fresh.full = true;
  assert(!settings_save(fresh, was, set));

  FakeStore old;
  SettingsOld block = {22, 6, 0, 1, {}};
  block.best[8] = 41, block.best[14] = 5, block.best[22] = 99;
  old.put("set", &block, sizeof block);
  set = settings_load(old);
  assert(set.app == SNAKE && set.brightness == 6 && set.sound == 0 && set.wifi == 1 && !strcmp(set.name, BADGE_DEFAULT_NAME));
  assert(set.best[JUMP] == 41 && set.best[SNAKE] == 99 && old.getUShort("best.DOOM", 0) == 5);
  was = set, set.best[SNAKE] = 120;
  assert(settings_save(old, set, was) && settings_load(old).best[SNAKE] == 120);

  // Networks forgotten stay forgotten: the empty list is loaded as one, so those of wifi_secret.h are not taken again.
  FakeStore wifi;
  NetConfig net = {}, back_net;
  assert(!net_load(wifi, back_net));
  assert(net_add(net, "home", "password1") && net_add(net, "phone", "password2") && net_set_password(net.ota, "update-me"));
  assert(net_save(wifi, net) && net_load(wifi, back_net) && back_net.n == 2 && !strcmp(back_net.nets[1].ssid, "phone"));
  net_forget_all(net);
  assert(net_save(wifi, net) && net_load(wifi, back_net) && back_net.n == 0 && !strcmp(back_net.ota, "update-me"));

  puts("settings_store.h and net_config.h ok");
}
