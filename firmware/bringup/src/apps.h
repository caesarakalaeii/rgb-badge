// The badge's apps in menu order: the SHOW group, then PLAY (each app says
// which). The first is the one a new badge starts with. Each app is one
// header (src/badge_app.h says what an app may do).
#pragma once
#include "app_saver.h"
#include "app_mascot.h"
#include "app_kaomoji.h"
#include "app_fluid.h"
#include "app_badapple.h"
#include "app_doomdemo.h"
#include "app_jump.h"
#include "app_flap.h"
#include "app_react.h"
#include "app_dodge.h"
#include "app_tower.h"
#include "app_safari.h"
#include "app_doom.h"

const BadgeApp BADGE_APPS[] = {APP_SAVER, APP_MASCOT, APP_KAOMOJI, APP_FLUID, APP_BADAPPLE, APP_DOOMDEMO, APP_JUMP, APP_FLAP, APP_REACT, APP_DODGE, APP_TOWER, APP_SAFARI, APP_DOOM};
constexpr int BADGE_APP_COUNT = sizeof BADGE_APPS / sizeof *BADGE_APPS;
