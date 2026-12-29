// The networks the badge may join and its passwords, in a key-value store as settings_store.h.
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>

constexpr int NET_MAX = 5, NET_SSID_MAX = 32, NET_PASS_MIN = 8, NET_PASS_MAX = 63;
constexpr int NET_OWN_CHARS = 10;  // as many as a line of the matrix shows
constexpr char NET_LIST_KEY[] = "nets", NET_OTA_KEY[] = "ota", NET_STREAM_KEY[] = "stream", NET_OWN_KEY[] = "own";

struct NetEntry {
  char ssid[NET_SSID_MAX + 1], pass[NET_PASS_MAX + 1];
};
struct NetConfig {
  uint8_t n;
  NetEntry nets[NET_MAX];
  char ota[NET_PASS_MAX + 1], stream[NET_PASS_MAX + 1];  // empty: no updates, no stream
  char own[NET_OWN_CHARS + 1];  // the password of the badge's own network; empty: not made yet
};

inline bool net_password_ok(const std::string &pass) { return pass.size() >= (size_t)NET_PASS_MIN && pass.size() <= (size_t)NET_PASS_MAX; }

inline void net_forget(NetConfig &c, const std::string &ssid) {
  for (int i = 0; i < c.n; i++) {
    if (ssid != c.nets[i].ssid) continue;
    memmove(&c.nets[i], &c.nets[i + 1], (c.n - i - 1) * sizeof(NetEntry));
    c.nets[--c.n] = {};
    return;
  }
}

// A new password for the badge's own network. 50 random bits, as a caught login can be tried out offline.
// random() gives 32 of them; no 0, O, 1 or I, for whoever types it off the matrix.
template <class Random> void net_make_own(NetConfig &c, Random random) {
  for (int i = 0; i < NET_OWN_CHARS; i++) c.own[i] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"[random() >> 27];
  c.own[NET_OWN_CHARS] = 0;
}

// Forgets every network and the password of the badge's own, and keeps those for updates and the stream.
// Once saved, the empty list counts: the networks of wifi_secret.h do not come back.
inline void net_forget_all(NetConfig &c) {
  memset(c.nets, 0, sizeof c.nets);
  memset(c.own, 0, sizeof c.own);
  c.n = 0;
}

// An empty password is an open network. A known network gets the new password.
inline bool net_add(NetConfig &c, const std::string &ssid, const std::string &pass) {
  if (ssid.empty() || ssid.size() > (size_t)NET_SSID_MAX || (!pass.empty() && !net_password_ok(pass))) return false;
  net_forget(c, ssid);
  if (c.n == NET_MAX) return false;
  NetEntry &e = c.nets[c.n++];
  e = {};
  memcpy(e.ssid, ssid.data(), ssid.size()), memcpy(e.pass, pass.data(), pass.size());
  return true;
}

inline bool net_set_password(char out[NET_PASS_MAX + 1], const std::string &pass) {
  if (!net_password_ok(pass)) return false;
  memset(out, 0, NET_PASS_MAX + 1);
  memcpy(out, pass.data(), pass.size());
  return true;
}

// The stream sends its password in the clear, so it must not open the updates too.
inline bool net_passwords_differ(const NetConfig &c) { return !c.stream[0] || strcmp(c.ota, c.stream); }

template <class Store> bool net_load(Store &store, NetConfig &c) {
  c = {};
  if (store.isKey(NET_OWN_KEY)) store.getString(NET_OWN_KEY, c.own, sizeof c.own);
  if (strlen(c.own) != NET_OWN_CHARS) c.own[0] = 0;
  if (!store.isKey(NET_LIST_KEY)) return false;
  store.getBytes(NET_LIST_KEY, c.nets, sizeof c.nets);
  for (NetEntry &e : c.nets) e.ssid[NET_SSID_MAX] = e.pass[NET_PASS_MAX] = 0;
  while (c.n < NET_MAX && c.nets[c.n].ssid[0]) c.n++;
  if (store.isKey(NET_OTA_KEY)) store.getString(NET_OTA_KEY, c.ota, sizeof c.ota);
  if (store.isKey(NET_STREAM_KEY)) store.getString(NET_STREAM_KEY, c.stream, sizeof c.stream);
  return true;
}

// On its own: saving the networks too would end what wifi_secret.h still fills in.
template <class Store> bool net_save_own(Store &store, const NetConfig &c) { return store.putString(NET_OWN_KEY, c.own) > 0; }

template <class Store> bool net_save(Store &store, const NetConfig &c) {
  bool ok = store.putBytes(NET_LIST_KEY, c.nets, sizeof c.nets) > 0;
  if (c.ota[0]) ok &= store.putString(NET_OTA_KEY, c.ota) > 0;
  if (c.stream[0]) ok &= store.putString(NET_STREAM_KEY, c.stream) > 0;
  return ok;
}
