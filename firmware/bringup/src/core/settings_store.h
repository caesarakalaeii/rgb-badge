// The badge's settings in a key-value store (Preferences on the badge). The app and the best
// scores are kept by the app's name, so apps can come, go and move in the list; the score of an
// app left out of a build waits for it to come back.
#pragma once
#include <stdio.h>
#include "core/badge.h"

constexpr size_t SETTINGS_KEY_SIZE = 16;  // NVS allows 15 characters
constexpr char SETTINGS_APP[] = "app", SETTINGS_SOUND[] = "sound", SETTINGS_WIFI[] = "wifi", SETTINGS_LIGHT[] = "light",
               SETTINGS_NAME[] = "name", SETTINGS_MEET[] = "meet", SETTINGS_LOOK[] = "look", SETTINGS_FLIP[] = "flip", SETTINGS_LINK[] = "link";

inline void settings_best_key(char key[SETTINGS_KEY_SIZE], const char *app) { snprintf(key, SETTINGS_KEY_SIZE, "best.%s", app); }
inline void settings_hide_key(char key[SETTINGS_KEY_SIZE], const char *app) { snprintf(key, SETTINGS_KEY_SIZE, "hide.%s", app); }

// Up to 2026-12-27 the settings were one block under "set", with the app and the scores by their place in this list.
constexpr char SETTINGS_OLD_KEY[] = "set";
constexpr const char *SETTINGS_OLD_APPS[] = {"SAVER", "MASCOT", "KAOMOJI", "FLUID", "BADAPPLE", "DOOMDEMO", "CRYSIS", "STREAM",
                                             "JUMP", "FLAP", "REACT", "DODGE", "TOWER", "SAFARI", "DOOM", "ECHO",
                                             "BLEND", "CROSS", "DASH", "QUEST", "MAZE", "DEFEND", "SNAKE"};
constexpr int SETTINGS_OLD_COUNT = sizeof SETTINGS_OLD_APPS / sizeof *SETTINGS_OLD_APPS;
struct SettingsOld {
  uint8_t app, brightness, sound, wifi;
  uint16_t best[32];
};

// SETTINGS_LIGHT is written last: it marks the move as done.
template <class Store> void settings_migrate(Store &store) {
  SettingsOld old;
  if (store.isKey(SETTINGS_LIGHT) || !store.isKey(SETTINGS_OLD_KEY)) return;
  if (store.getBytes(SETTINGS_OLD_KEY, &old, sizeof old) != sizeof old) return;
  char key[SETTINGS_KEY_SIZE];
  for (int i = 0; i < SETTINGS_OLD_COUNT; i++) {
    settings_best_key(key, SETTINGS_OLD_APPS[i]);
    if (old.best[i]) store.putUShort(key, old.best[i]);
  }
  if (old.app < SETTINGS_OLD_COUNT) store.putString(SETTINGS_APP, SETTINGS_OLD_APPS[old.app]);
  store.putUChar(SETTINGS_SOUND, old.sound);
  store.putUChar(SETTINGS_WIFI, old.wifi);
  store.putUChar(SETTINGS_LIGHT, old.brightness);
}

template <class Store> BadgeSettings settings_load(Store &store) {
  settings_migrate(store);
  BadgeSettings set = BADGE_DEFAULTS;
  char name[SETTINGS_KEY_SIZE] = "", key[SETTINGS_KEY_SIZE];
  if (store.isKey(SETTINGS_APP)) store.getString(SETTINGS_APP, name, sizeof name);
  int app = badge_app_index(name);
  if (app >= 0) set.app = (uint8_t)app;
  set.brightness = store.getUChar(SETTINGS_LIGHT, set.brightness);
  set.sound = store.getUChar(SETTINGS_SOUND, set.sound);
  set.wifi = store.getUChar(SETTINGS_WIFI, set.wifi);
  set.meet = store.getUChar(SETTINGS_MEET, set.meet);
  if (store.isKey(SETTINGS_LOOK) && store.getBytes(SETTINGS_LOOK, &set.look, sizeof set.look) != sizeof set.look) set.look = BADGE_DEFAULT_LOOK;
  look_check(set.look);
  if (store.isKey(SETTINGS_NAME)) store.getString(SETTINGS_NAME, set.name, sizeof set.name);
  set.flip = store.getUChar(SETTINGS_FLIP, set.flip);
  if (store.isKey(SETTINGS_LINK)) store.getString(SETTINGS_LINK, set.link, sizeof set.link);
  for (int i = 0; i < BADGE_APP_COUNT; i++) {
    settings_best_key(key, BADGE_APPS[i].name);
    set.best[i] = store.getUShort(key, 0);
    settings_hide_key(key, BADGE_APPS[i].name);
    if (store.getUChar(key, 0)) set.hidden |= 1u << i;
  }
  return set;
}

// Writes what differs from `was`. False if the store refused any of it.
template <class Store> bool settings_save(Store &store, const BadgeSettings &now, const BadgeSettings &was) {
  bool ok = true;
  char key[SETTINGS_KEY_SIZE];
  if (now.app != was.app) ok &= store.putString(SETTINGS_APP, BADGE_APPS[now.app].name) > 0;
  if (now.brightness != was.brightness) ok &= store.putUChar(SETTINGS_LIGHT, now.brightness) > 0;
  if (now.sound != was.sound) ok &= store.putUChar(SETTINGS_SOUND, now.sound) > 0;
  if (now.wifi != was.wifi) ok &= store.putUChar(SETTINGS_WIFI, now.wifi) > 0;
  if (memcmp(&now.look, &was.look, sizeof now.look)) ok &= store.putBytes(SETTINGS_LOOK, &now.look, sizeof now.look) > 0;
  if (now.meet != was.meet) ok &= store.putUChar(SETTINGS_MEET, now.meet) > 0;
  if (now.flip != was.flip) ok &= store.putUChar(SETTINGS_FLIP, now.flip) > 0;
  if (strcmp(now.link, was.link)) ok &= store.putString(SETTINGS_LINK, now.link) > 0 || !*now.link;  // it counts the characters
  if (strcmp(now.name, was.name)) ok &= store.putString(SETTINGS_NAME, now.name) > 0;
  for (int i = 0; i < BADGE_APP_COUNT; i++) {
    if ((now.hidden ^ was.hidden) >> i & 1) {
      settings_hide_key(key, BADGE_APPS[i].name);
      ok &= store.putUChar(key, now.hidden >> i & 1) > 0;
    }
    if (now.best[i] == was.best[i]) continue;
    settings_best_key(key, BADGE_APPS[i].name);
    ok &= store.putUShort(key, now.best[i]) > 0;
  }
  return ok;
}
