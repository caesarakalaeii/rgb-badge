// Two badges talking to each other (docs/adr/0015). Each badge that runs an
// app with a link broadcasts one LinkPacket ten times a second: who it is, how
// it hears the other, a shared clock and 24 bytes of the app's own. A packet
// always holds the sender's whole state, so a lost one costs a tenth of a
// second and nothing needs an answer. How near the other is comes from the
// signal's strength. No Arduino dependency: src/main.cpp has the radio, and
// test/test_link.cpp runs two badges against each other on the PC.
//
// Anybody can send such packets, so nothing in one is trusted: link_receive()
// checks the frame, and the apps check what they read out of `data`.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "core/meet.h"

enum : uint8_t { LINK_NONE, LINK_RADAR, LINK_DUEL, LINK_SYNC, LINK_TAG, LINK_AQUARIUM };  // BadgeApp::link, the app a packet belongs to
constexpr uint8_t LINK_VERSION = 3;  // another version's packets are ignored
constexpr int LINK_DATA = 24;
constexpr uint32_t LINK_SEND_MS = 100;
constexpr uint32_t LINK_GONE_MS = 3000;      // silent this long: the other badge is gone

struct LinkPacket {
  char magic[4];      // "BDGL"
  uint8_t version, app;
  int8_t heard;       // dBm at which the sender hears `to`
  uint8_t motion;     // how hard it is being moved, in hundredths of a g
  uint32_t id, to;    // the sender, and the badge it has picked (0: none)
  uint32_t clock;     // the shared clock when this was sent, ms
  uint8_t temp, volts, watts;  // its board in degrees C, its USB-C contract, its LED power
  uint8_t bump, press;         // how long ago it was knocked and its middle button pressed, in 10 ms; 255: longer
  char name[BADGE_NAME_MAX + 1];  // its owner's
  uint8_t data[LINK_DATA];     // the app's
};
static_assert(sizeof(LinkPacket) == 116, "both badges must agree on the packet");

// How near, by the signal. Tuned by trying (RADAR shows it); a body in between makes a badge seem further away.
enum : uint8_t { LZ_TOUCH, LZ_CLOSE, LZ_ROOM, LZ_FAR };
constexpr const char *LINK_ZONES[] = {"TOUCH", "CLOSE", "ROOM", "FAR"};
constexpr float LINK_ZONE_DBM[] = {-38, -55, -72};  // at least this strong
constexpr float LINK_ZONE_KEEP_DB = 4;              // a zone is left only when the signal is this much weaker

constexpr float LINK_BUMP_G = 0.7f;           // change of acceleration between two frames that is a knock
constexpr uint32_t LINK_BUMP_SAME_MS = 350;   // two knocks this close together are the same one
constexpr uint32_t LINK_PRESS_SAME_MS = 2500; // two presses this close together are meant for each other

struct Link {
  uint32_t id;     // this badge's
  uint32_t now;    // ms, set by the platform before every call
  uint32_t ahead;  // the shared clock is this much ahead of now
  LinkPacket out, in;  // what this badge sends, and the last packet of the other one
  bool heard;      // `in` holds something
  bool hold;       // the app sticks to this badge, even if another one is nearer
  uint32_t heard_at;
  float rssi, rssi_slow;  // the other badge's signal, smoothed over half a second and over some seconds
  uint8_t zone;
  float acc[3], motion;
  uint32_t bump_at, press_at, peer_bump_at, peer_press_at;
  bool bump, press, peer_bump, peer_press;  // those times are set, and not used up
};

inline uint32_t link_clock(const Link &l) { return l.now + l.ahead; }
// Signed, as a packet can carry a time a little after the frame's now.
inline bool link_within(const Link &l, uint32_t at, uint32_t ms) { return (int32_t)(l.now - at) < (int32_t)ms; }
inline bool link_here(const Link &l) { return l.heard && link_within(l, l.heard_at, LINK_GONE_MS); }
// The other badge, running the same app: only then is in.data this app's.
inline bool link_same(const Link &l) { return link_here(l) && l.in.app == l.out.app; }
// Coming (+1), going (-1) or neither, by the signal.
inline int link_trend(const Link &l) { return (l.rssi > l.rssi_slow + 4) - (l.rssi < l.rssi_slow - 4); }

// A name for a badge, always the same for the same one: for telling apart two whose owners' names are the same.
inline const char *link_nick(uint32_t id) {
  static const char *const NAMES[16] = {"OTTER", "FOX", "RAVEN", "LYNX", "GECKO", "MOOSE", "NEWT", "PANDA",
                                        "SQUID", "HERON", "BADGER", "MOTH", "KOALA", "WOLF", "CRAB", "TAPIR"};
  return NAMES[id * 2654435761u >> 28];
}

inline const char *link_name(const Link &l) { return strcmp(l.in.name, l.out.name) ? l.in.name : link_nick(l.in.id); }  // the other badge's

inline void link_begin(Link &l, uint32_t id) {
  memset(&l, 0, sizeof l);
  l.id = id;
  memcpy(l.out.magic, "BDGL", 4);
  l.out.version = LINK_VERSION, l.out.id = id, l.out.bump = l.out.press = 255;
}

// A packet came in at time `at`, `rssi` dBm strong. False if it is not one, or not from the badge that counts:
// the nearest one, or the one the app holds on to.
// ponytail: one other badge at a time; a table of them once there are more than two.
inline bool link_receive(Link &l, const uint8_t *bytes, int n, int rssi, uint32_t at) {
  LinkPacket p;
  if (n != (int)sizeof p) return false;
  memcpy(&p, bytes, sizeof p);
  if (memcmp(p.magic, "BDGL", 4) || p.version != LINK_VERSION || !p.id || p.id == l.id) return false;
  if (!badge_clean_name(p.name, p.name, sizeof p.name)) strcpy(p.name, link_nick(p.id));
  bool same = link_here(l) && p.id == l.in.id;
  if (link_here(l) && !same && (l.hold || rssi < l.rssi + 6)) return false;
  if (!same) l.rssi = l.rssi_slow = (float)rssi, l.zone = LZ_FAR, l.peer_bump = l.peer_press = false;
  l.rssi += (rssi - l.rssi) * 0.25f, l.rssi_slow += (rssi - l.rssi_slow) * 0.03f;
  l.in = p, l.heard = true, l.heard_at = at;
  // The clock furthest ahead wins, so all badges end up on the same one without a master.
  int32_t lead = (int32_t)(p.clock - (at + l.ahead));
  if (lead > 0) l.ahead += lead;
  if (p.bump < 255) l.peer_bump = true, l.peer_bump_at = at - p.bump * 10u;
  if (p.press < 255) l.peer_press = true, l.peer_press_at = at - p.press * 10u;
  return true;
}

// Once a frame, before the app: how the badge is moved and pressed, how near the other is, and the packet's head.
inline void link_tick(Link &l, uint8_t app, const char *name, const float acc[3], bool pressed) {
  if (l.out.app != app) {  // another app: nothing of the last one's stays
    memset(l.out.data, 0, sizeof l.out.data);
    l.out.app = app, l.hold = l.bump = l.press = false;
    memcpy(l.acc, acc, sizeof l.acc);
  }
  float d = sqrtf((acc[0] - l.acc[0]) * (acc[0] - l.acc[0]) + (acc[1] - l.acc[1]) * (acc[1] - l.acc[1]) + (acc[2] - l.acc[2]) * (acc[2] - l.acc[2]));
  memcpy(l.acc, acc, sizeof l.acc);
  l.motion = fmaxf(l.motion * 0.95f, d);
  if (d > LINK_BUMP_G && !(l.out.bump < 50)) l.bump = true, l.bump_at = l.now, l.out.bump = 0;
  else if (l.out.bump < 255) l.out.bump = link_within(l, l.bump_at, 2550) ? (uint8_t)((l.now - l.bump_at) / 10) : 255;
  if (pressed) l.press = true, l.press_at = l.now, l.out.press = 0;
  else if (l.out.press < 255) l.out.press = link_within(l, l.press_at, 2550) ? (uint8_t)((l.now - l.press_at) / 10) : 255;

  uint8_t zone = LZ_FAR;
  for (int z = LZ_FAR - 1; z >= 0; z--)
    if (l.rssi > LINK_ZONE_DBM[z] - (l.zone <= z ? LINK_ZONE_KEEP_DB : 0)) zone = (uint8_t)z;
  l.zone = zone;

  memset(l.out.name, 0, sizeof l.out.name);
  snprintf(l.out.name, sizeof l.out.name, "%s", name);
  l.out.motion = (uint8_t)fminf(l.motion * 100, 255);
  l.out.to = link_here(l) ? l.in.id : 0;
  l.out.heard = link_here(l) ? (int8_t)fmaxf(l.rssi, -127) : 0;
  l.out.clock = link_clock(l);
}

// Both badges knocked against each other, or both middle buttons pressed at about the same time. Once for each time.
inline bool link_bumped(Link &l) {
  if (!link_here(l) || !l.bump || !l.peer_bump || l.zone > LZ_CLOSE) return false;
  int32_t d = (int32_t)(l.bump_at - l.peer_bump_at);
  if (d > (int32_t)LINK_BUMP_SAME_MS || -d > (int32_t)LINK_BUMP_SAME_MS) return false;
  return !(l.bump = false);
}
inline bool link_agreed(Link &l) {
  if (link_bumped(l)) return true;
  if (!link_here(l) || !l.press || !l.peer_press) return false;
  int32_t d = (int32_t)(l.press_at - l.peer_press_at);
  if (d > (int32_t)LINK_PRESS_SAME_MS || -d > (int32_t)LINK_PRESS_SAME_MS) return false;
  return !(l.press = false);
}
// This badge was knocked or pressed a moment ago: if the other one has started already, it meant this one.
inline bool link_asked(const Link &l) {
  return (l.bump_at && link_within(l, l.bump_at, 4000)) || (l.press_at && link_within(l, l.press_at, 4000));
}
