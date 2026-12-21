// Doom's own attract-mode demo, recorded from the shareware episode and
// played back from flash (src/doomdemo_art.h, made by
// host/doomdemo_record.py): 64 x 40 in colour at Doom's 35 frames a second,
// sideways. Middle pauses, top skips 10 s back, bottom 10 s on.
#pragma once
#include "doomdemo_art.h"
#include "video.h"

inline void doomdemo_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) { video_app_frame(*(VideoApp *)state, DOOMDEMO_VIDEO, f, grb); }

constexpr BadgeApp APP_DOOMDEMO = {"DOOMDEMO", BADGE_SHOW, sizeof(VideoApp), true, nullptr, doomdemo_app_frame};
