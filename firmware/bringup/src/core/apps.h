// The badge's apps in menu order: the SHOW group, then PLAY (each app says
// which). The first is the one a new badge starts with. Each app is one
// header (src/core/badge_app.h says what an app may do).
#pragma once
#ifdef BADGE_SELECTED_APPS
#include "apps_selected.h"  // written by select_apps.py
#else
#include "apps/app_saver.h"
#include "apps/app_mascot.h"
#include "apps/app_kaomoji.h"
#include "apps/app_fluid.h"
#include "apps/app_aquarium.h"
#include "apps/app_badapple.h"
#include "apps/app_doomdemo.h"
#include "apps/app_crysis.h"
#include "apps/app_stream.h"
#include "apps/app_jump.h"
#include "apps/app_flap.h"
#include "apps/app_react.h"
#include "apps/app_dodge.h"
#include "apps/app_tower.h"
#include "apps/app_safari.h"
#include "apps/app_doom.h"
#include "apps/app_echo.h"
#include "apps/app_blend.h"
#include "apps/app_cross.h"
#include "apps/app_dash.h"
#include "apps/app_quest.h"
#include "apps/app_maze.h"
#include "apps/app_defend.h"
#include "apps/app_snake.h"
#include "apps/app_radar.h"
#include "apps/app_sync.h"
#include "apps/app_duel.h"
#include "apps/app_tag.h"

const BadgeApp BADGE_APPS[] = {APP_SAVER, APP_MASCOT, APP_KAOMOJI, APP_FLUID, APP_AQUARIUM, APP_BADAPPLE, APP_DOOMDEMO, APP_CRYSIS, APP_STREAM, APP_JUMP, APP_FLAP, APP_REACT, APP_DODGE, APP_TOWER, APP_SAFARI, APP_DOOM, APP_ECHO, APP_BLEND, APP_CROSS, APP_DASH, APP_QUEST, APP_MAZE, APP_DEFEND, APP_SNAKE, APP_RADAR, APP_SYNC, APP_DUEL, APP_TAG};
#endif
constexpr int BADGE_APP_COUNT = sizeof BADGE_APPS / sizeof *BADGE_APPS;
