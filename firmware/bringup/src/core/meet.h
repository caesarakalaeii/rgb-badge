// Badges noticing each other: what a badge says about itself in its Bluetooth beacon, and what
// it makes of the beacons it hears. The radio is the platform's (src/main.cpp).
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "core/name_font.h"

constexpr int BADGE_NAME_MAX = 64;  // room for anybody's: what does not fit across the matrix runs through
constexpr int MEET_NAME_MAX = 16;   // as much of it as a beacon holds
constexpr char BADGE_DEFAULT_NAME[] = "UWU";

// Capitals, and only what the fonts can show, as much as `out` holds. False if nothing is left; out is then unchanged.
template <size_t SIZE> inline bool badge_clean_name(char (&out)[SIZE], const char *in, size_t n) {
  char clean[SIZE] = {};
  int have = 0;
  bool seen = false;
  for (size_t i = 0; i < n && in[i] && have < (int)SIZE - 1; i++) {
    char c = in[i] >= 'a' && in[i] <= 'z' ? (char)(in[i] - 'a' + 'A') : in[i];
    if (c == ' ' ? !seen : !name_glyph(c)) continue;
    clean[have++] = c, seen = true;
  }
  while (have && clean[have - 1] == ' ') clean[--have] = 0;
  if (have) memcpy(out, clean, sizeof clean);
  return have > 0;
}

struct MeetBeacon {
  uint32_t id;    // random, new each time MEET is switched on
  uint8_t bumps;  // counts the knocks this badge has felt
  char name[MEET_NAME_MAX + 1];
};

// The beacon as Bluetooth manufacturer data: company, "MC", version, id, bumps, name.
constexpr uint8_t MEET_MARK[] = {0xFF, 0xFF, 'M', 'C', 1};  // 0xFFFF: the company number for tests
constexpr size_t MEET_HEAD = sizeof MEET_MARK + 5, MEET_BYTES = MEET_HEAD + MEET_NAME_MAX;

inline size_t meet_pack(const MeetBeacon &b, uint8_t out[MEET_BYTES]) {
  memcpy(out, MEET_MARK, sizeof MEET_MARK);
  for (int i = 0; i < 4; i++) out[sizeof MEET_MARK + i] = (uint8_t)(b.id >> 8 * i);
  out[MEET_HEAD - 1] = b.bumps;
  size_t n = strlen(b.name);
  memcpy(out + MEET_HEAD, b.name, n);
  return MEET_HEAD + n;
}

inline bool meet_parse(const uint8_t *data, size_t n, MeetBeacon &b) {
  if (n <= MEET_HEAD || n > MEET_BYTES || memcmp(data, MEET_MARK, sizeof MEET_MARK)) return false;
  b.id = 0;
  for (int i = 0; i < 4; i++) b.id |= (uint32_t)data[sizeof MEET_MARK + i] << 8 * i;
  b.bumps = data[MEET_HEAD - 1];
  return badge_clean_name(b.name, (const char *)data + MEET_HEAD, n - MEET_HEAD);
}

enum MeetRange : uint8_t { MEET_FAR, MEET_NEAR, MEET_CLOSE };
enum MeetEvent : uint8_t { MEET_NONE, MEET_ARRIVED, MEET_HIGH_FIVE, MEET_LEFT };

// Signal strength in dBm. To be tuned on two worn badges.
constexpr float MEET_CLOSE_DBM = -55, MEET_NEAR_DBM = -72;
constexpr float MEET_SLACK_DB = 8;         // a range is left this much below where it is entered
constexpr float MEET_SMOOTH = 0.25f;       // the weight of a new reading
constexpr float MEET_IN_S = 0.6f, MEET_OUT_S = 4;  // how long a new range must hold: coming, going
constexpr float MEET_SILENT_S = 15;        // unheard for this long: gone
constexpr float MEET_FORGET_S = 180;       // back within this long: no new greeting
constexpr float MEET_NOTICE_S = 4;         // how long apps show an event
constexpr float MEET_BUMP_G = 1.1f;        // a change of acceleration between two frames that is a knock
constexpr float MEET_BUMP_GAP_S = 0.5f;    // knocks closer together are one
constexpr float MEET_TOGETHER_S = 1.5f;    // knocks on both badges within this long: a high five
constexpr float MEET_LONG_AGO = 1e6f;
constexpr int MEET_PEERS = 12;

struct MeetPeer {
  MeetBeacon beacon;
  bool used, here;
  float dbm, silent;
  MeetRange range;
  float change;   // seconds the signal has asked for another range
  float greeted;  // seconds since its greeting
  float knocked;  // seconds since its last knock
};

struct Meet {
  MeetPeer peers[MEET_PEERS];
  MeetEvent event;                    // the last one, for MEET_NOTICE_S
  char event_name[MEET_NAME_MAX + 1];
  float event_t;                      // seconds since it
  MeetRange nearest;
  float close_t;                      // seconds someone has been close
  uint8_t bumps;                      // this badge's knocks
  float knocked;
  float last[3];
  bool moving;                        // last holds a reading
};

inline void meet_begin(Meet &m) {
  m = {};
  m.knocked = MEET_LONG_AGO;
}

inline void meet_tell(Meet &m, MeetEvent event, const char *name) {
  if (m.event == MEET_HIGH_FIVE && event != MEET_HIGH_FIVE) return;
  m.event = event, m.event_t = 0;
  strcpy(m.event_name, name);
}

// A peer's place in the table: its own, a free one, or that of the badge that matters least.
inline MeetPeer &meet_slot(Meet &m, uint32_t id) {
  MeetPeer *worst = &m.peers[0];
  auto worth = [](const MeetPeer &p) { return !p.used ? -1e9f : (p.here ? 1000 : 0) + p.dbm - p.silent; };
  for (MeetPeer &p : m.peers) {
    if (p.used && p.beacon.id == id) return p;
    if (worth(p) < worth(*worst)) worst = &p;
  }
  return *worst;
}

// A beacon came in. Call for each, between frames.
inline void meet_hear(Meet &m, const MeetBeacon &b, int dbm) {
  MeetPeer &p = meet_slot(m, b.id);
  if (!p.used || p.beacon.id != b.id) {
    p = {};
    p.used = true, p.dbm = dbm, p.greeted = p.knocked = MEET_LONG_AGO;
  } else {
    p.dbm += (dbm - p.dbm) * MEET_SMOOTH;
    if (p.beacon.bumps != b.bumps) p.knocked = 0;
  }
  p.beacon = b, p.silent = 0;
}

inline MeetRange meet_range(const MeetPeer &p) {
  if (p.silent > MEET_SILENT_S) return MEET_FAR;
  if (p.dbm > MEET_CLOSE_DBM - (p.range == MEET_CLOSE ? MEET_SLACK_DB : 0)) return MEET_CLOSE;
  return p.dbm > MEET_NEAR_DBM - (p.range >= MEET_NEAR ? MEET_SLACK_DB : 0) ? MEET_NEAR : MEET_FAR;
}

inline void meet_feel(Meet &m, const float acc[3]) {
  float jolt = 0;
  for (int i = 0; i < 3; i++) jolt += (acc[i] - m.last[i]) * (acc[i] - m.last[i]), m.last[i] = acc[i];
  if (m.moving && sqrtf(jolt) > MEET_BUMP_G && m.knocked > MEET_BUMP_GAP_S) m.bumps++, m.knocked = 0;
  m.moving = true;
}

inline void meet_tick(Meet &m, const float acc[3], float dt) {
  m.knocked += dt, m.event_t += dt;
  if (m.event_t > MEET_NOTICE_S) m.event = MEET_NONE;
  meet_feel(m, acc);
  m.nearest = MEET_FAR;
  for (MeetPeer &p : m.peers) {
    if (!p.used) continue;
    p.silent += dt, p.greeted += dt, p.knocked += dt;
    MeetRange to = meet_range(p);
    p.change = to == p.range ? 0 : p.change + dt;
    if (p.silent > MEET_SILENT_S || p.change > (to > p.range ? MEET_IN_S : MEET_OUT_S)) p.range = to, p.change = 0;
    bool here = p.range >= MEET_NEAR;
    if (here && !p.here && p.greeted > MEET_FORGET_S) p.greeted = 0, meet_tell(m, MEET_ARRIVED, p.beacon.name);
    if (!here && p.here) meet_tell(m, MEET_LEFT, p.beacon.name);
    p.here = here;
    if (p.range > m.nearest) m.nearest = p.range;
    if (p.range == MEET_CLOSE && p.knocked < MEET_TOGETHER_S && m.knocked < MEET_TOGETHER_S) {
      p.knocked = m.knocked = MEET_LONG_AGO;
      meet_tell(m, MEET_HIGH_FIVE, p.beacon.name);
    }
    if (p.silent > MEET_FORGET_S) p.used = false;
  }
  m.close_t = m.nearest == MEET_CLOSE ? m.close_t + dt : 0;
}
