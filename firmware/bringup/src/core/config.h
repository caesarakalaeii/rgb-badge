// The settings as the page in web/ reads and writes them: JSON out, one key and value at a time in.
// Passwords only go in; the JSON says whether they are set.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include "core/badge.h"
#include "core/net_config.h"

// The scenes built into this firmware, by name.
struct ConfigScenes {
  const char *const *names;
  int n;
  bool has(const std::string &name) const {
    for (int i = 0; i < n; i++)
      if (name == names[i]) return true;
    return false;
  }
};

inline std::string config_quote(const char *s) {
  std::string out = "\"";
  char code[8];
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') out += '\\', out += *s;
    else if ((uint8_t)*s < 0x20) snprintf(code, sizeof code, "\\u%04x", *s), out += code;
    else out += *s;
  }
  return out + '"';
}
inline std::string config_colour(const uint8_t rgb[3]) {
  char s[10];
  snprintf(s, sizeof s, "\"#%02x%02x%02x\"", rgb[0], rgb[1], rgb[2]);
  return s;
}
template <class Item> inline std::string config_list(int n, Item item) {
  std::string out = "[";
  for (int i = 0; i < n; i++) {
    std::string s = item(i);
    if (!s.empty()) out += (out.size() > 1 ? "," : "") + s;
  }
  return out + "]";
}
inline std::string config_scene(bool on, const char *art, const char *text) {
  return std::string("{\"on\":") + (on ? "true" : "false") + ",\"art\":" + config_quote(art) + ",\"text\":" + config_quote(text) + "}";
}

inline std::string config_json(const BadgeSettings &s, const NetConfig &net, const ConfigScenes &built_in, bool setup_open) {
  const BadgeLook &l = s.look;
  std::string out = "{";
  auto add = [&](const char *key, const std::string &value) { out += (out.size() > 1 ? "," : "") + config_quote(key) + ":" + value; };
  auto flag = [](bool on) { return std::string(on ? "true" : "false"); };
  add("name", config_quote(s.name)), add("colour", config_colour(l.name_rgb));
  add("light", std::to_string(s.brightness)), add("sound", flag(s.sound));
  add("meet", flag(s.meet)), add("hello", flag(l.hello)), add("five", flag(l.five)), add("wifi", std::to_string(s.wifi));
  add("hold", std::to_string(l.hold_s)), add("app", config_quote(BADGE_APPS[s.app].name));
  add("theme", std::to_string(l.theme)), add("face", config_colour(l.face_rgb)), add("extras", config_colour(l.extras_rgb));
  add("apps", config_list(BADGE_APP_COUNT, [&](int i) { return config_quote(BADGE_APPS[i].name); }));
  add("hidden", config_list(BADGE_APP_COUNT, [&](int i) { return s.hidden >> i & 1 ? config_quote(BADGE_APPS[i].name) : ""; }));
  add("builtin", config_list(built_in.n, [&](int i) { return config_quote(built_in.names[i]); }));
  add("scenes", l.chosen ? config_list(l.scene_n, [&](int i) {
        const LookScene &c = l.scenes[i];
        return c.art[0] && !built_in.has(c.art) ? "" : config_scene(c.on, c.art, c.text);
      }) : config_list(built_in.n, [&](int i) { return config_scene(true, built_in.names[i], ""); }));
  add("flip", flag(s.flip)), add("link", config_quote(s.link));
  add("networks", config_list(net.n, [&](int i) { return config_quote(net.nets[i].ssid); }));
  add("setup", flag(setup_open)), add("ota", flag(net.ota[0])), add("stream", flag(net.stream[0]));
  return out + "}";
}

inline bool config_number(const std::string &v, int lo, int hi, uint8_t &out) {
  if (v.empty() || v.size() > 3 || v.find_first_not_of("0123456789") != std::string::npos) return false;
  int n = atoi(v.c_str());
  if (n < lo || n > hi) return false;
  out = (uint8_t)n;
  return true;
}
inline bool config_rgb(const std::string &v, uint8_t out[3]) {
  if (v.size() != 7 || v[0] != '#' || v.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
  unsigned long n = strtoul(v.c_str() + 1, nullptr, 16);
  out[0] = (uint8_t)(n >> 16), out[1] = (uint8_t)(n >> 8), out[2] = (uint8_t)n;
  return true;
}
// Calls each(part) for the parts of v between the marks; false as soon as one is refused.
template <class Each> inline bool config_split(const std::string &v, char mark, Each each) {
  for (size_t at = 0; at < v.size();) {
    size_t end = v.find(mark, at);
    if (end == std::string::npos) end = v.size();
    if (end > at && !each(v.substr(at, end - at))) return false;
    at = end + 1;
  }
  return true;
}

// A link for a QR code, or nothing.
inline bool config_link(const std::string &v, char out[QR_TEXT_MAX + 1]) {
  if (v.size() > (size_t)QR_TEXT_MAX) return false;
  for (char c : v)
    if (c <= ' ' || c > '~') return false;
  memset(out, 0, QR_TEXT_MAX + 1);
  memcpy(out, v.data(), v.size());
  return true;
}

// The scenes, a line each: 1 or 0 for shown, a comma, a built-in scene's name or nothing, a comma, the text.
inline bool config_scenes(BadgeLook &l, const std::string &v, const ConfigScenes &built_in) {
  l.chosen = 1, l.scene_n = 0;
  memset(l.scenes, 0, sizeof l.scenes);
  return config_split(v, '\n', [&](const std::string &line) {
    size_t art = line.find(','), text = art == std::string::npos ? art : line.find(',', art + 1);
    if (text == std::string::npos || l.scene_n == LOOK_SCENES) return false;
    std::string name = line.substr(art + 1, text - art - 1);
    LookScene &s = l.scenes[l.scene_n];
    s.on = line[0] == '1';
    if (!name.empty()) {
      if (name.size() > (size_t)LOOK_ART_MAX || !built_in.has(name)) return false;
      memcpy(s.art, name.c_str(), name.size() + 1);
    } else if (!look_clean_text(s.text, LOOK_TEXT_MAX, line.c_str() + text + 1, line.size() - text - 1)) {
      return true;  // nothing in it can be shown: left out
    }
    l.scene_n++;
    return true;
  });
}

// Whoever may change these can take the badge over, so SETUP has to be open on it.
inline bool config_needs_setup(const std::string &key) { return key == "network" || key == "forget" || key == "ota" || key == "stream"; }

// False if the key is not known or the value makes no sense; s and net may be half changed then.
inline bool config_apply(BadgeSettings &s, NetConfig &net, const ConfigScenes &built_in, const std::string &key, const std::string &v) {
  BadgeLook &l = s.look;
  if (key == "name") return badge_clean_name(s.name, v.c_str(), v.size());
  if (key == "colour") return config_rgb(v, l.name_rgb);
  if (key == "face") return config_rgb(v, l.face_rgb);
  if (key == "extras") return config_rgb(v, l.extras_rgb);
  if (key == "light") return config_number(v, 1, BADGE_LEVELS, s.brightness);
  if (key == "sound") return config_number(v, 0, 1, s.sound);
  if (key == "wifi") return config_number(v, 0, BADGE_WIFI_OWN, s.wifi);
  if (key == "meet") return config_number(v, 0, 1, s.meet);
  if (key == "hello") return config_number(v, 0, 1, l.hello);
  if (key == "five") return config_number(v, 0, 1, l.five);
  if (key == "hold") return config_number(v, 0, LOOK_HOLD_MAX_S, l.hold_s);
  if (key == "theme") return config_number(v, 0, LOOK_OWN_THEME, l.theme);
  if (key == "flip") return config_number(v, 0, 1, s.flip);
  if (key == "link") return config_link(v, s.link);
  if (key == "scenes") return config_scenes(l, v, built_in);
  if (key == "app") {
    int app = badge_app_index(v.c_str());
    if (app >= 0) s.app = (uint8_t)app;
    return app >= 0;
  }
  if (key == "hidden") {
    s.hidden = 0;
    return config_split(v, ',', [&](const std::string &name) {
      int app = badge_app_index(name.c_str());
      if (app >= 0) s.hidden |= 1u << app;
      return app >= 0;
    });
  }
  if (key == "scores") {
    memset(s.best, 0, sizeof s.best);
    return v == "reset";
  }
  if (key == "forget") return net_forget(net, v), true;
  if (key == "network") {  // the name, a line end, the password
    size_t end = v.find('\n');
    return end != std::string::npos && net_add(net, v.substr(0, end), v.substr(end + 1));
  }
  if (key == "ota") return net_set_password(net.ota, v);
  if (key == "stream") return net_set_password(net.stream, v);
  return false;
}
