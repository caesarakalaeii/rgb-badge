// Bad Apple!!, the shadow-art video, from flash (src/badapple_art.h, made by
// host/badapple_art.py): 64 x 40 in four greys at its own 30 frames a
// second, sideways. Middle pauses, top skips 10 s back, bottom 10 s on.
#pragma once
#include "badapple_art.h"
#include "video.h"

inline void badapple_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) { video_app_frame(*(VideoApp *)state, BADAPPLE_VIDEO, f, grb); }

constexpr BadgeApp APP_BADAPPLE = {"BADAPPLE", BADGE_SHOW, sizeof(VideoApp), true, nullptr, badapple_app_frame};
