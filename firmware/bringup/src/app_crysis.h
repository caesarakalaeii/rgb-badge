// Crysis, recorded: a clip of the game played back from flash, in colour and
// sideways (src/crysis_art.h, made by host/clip_art.py from a recording the
// badge's owner supplied, not in the repo: `python3 host/clip_art.py crysis.webm crysis 0 48 24`,
// its first 48 s). Middle pauses, top skips 10 s back, bottom 10 s
// on. Without the clip it shows its name and NO CLIP.
#pragma once
#include "video.h"

#if __has_include("crysis_art.h")
#include "crysis_art.h"

inline void crysis_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) { video_app_frame(*(VideoApp *)state, CRYSIS_VIDEO, f, grb); }

constexpr BadgeApp APP_CRYSIS = {"CRYSIS", BADGE_SHOW, sizeof(VideoApp), true, nullptr, crysis_app_frame};
#else
inline void crysis_app_frame(void *, BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t GREY[3] = {5, 5, 5};
  uint8_t c[3];
  badge_colour(f.light, GREY, c);
  memset(grb, 0, sizeof(BadgeGrb));
  badge_text(grb, (LED_W - badge_text_width("CRYSIS")) / 2, 26, "CRYSIS", c);
  badge_text(grb, (LED_W - badge_text_width("NO CLIP")) / 2, 34, "NO CLIP", c);
}

constexpr BadgeApp APP_CRYSIS = {"CRYSIS", BADGE_SHOW, 0, false, nullptr, crysis_app_frame};
#endif
