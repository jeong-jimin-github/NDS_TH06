// Input, mapped onto EoSD's TouhouButton bit set so the ported game logic reads
// exactly as it does upstream.
//
// DS mapping:
//   D-Pad        -> UP/DOWN/LEFT/RIGHT
//   A, Y         -> SHOOT
//   B, X         -> BOMB
//   R            -> FOCUS      (also latched by the FOCUS touch button)
//   L            -> SKIP
//   START        -> ENTER
//   SELECT       -> MENU
//   touch BOMB   -> BOMB (one frame)
#pragma once

#include "fx.h"

enum TouhouButton
{
    TH_BUTTON_SHOOT = 1 << 0,
    TH_BUTTON_BOMB = 1 << 1,
    TH_BUTTON_FOCUS = 1 << 2,
    TH_BUTTON_MENU = 1 << 3,
    TH_BUTTON_UP = 1 << 4,
    TH_BUTTON_DOWN = 1 << 5,
    TH_BUTTON_LEFT = 1 << 6,
    TH_BUTTON_RIGHT = 1 << 7,
    TH_BUTTON_SKIP = 1 << 8,
    TH_BUTTON_ENTER = 1 << 12,
    TH_BUTTON_DIRECTION = TH_BUTTON_UP | TH_BUTTON_DOWN | TH_BUTTON_LEFT | TH_BUTTON_RIGHT,
    TH_BUTTON_ANY = 0xFFFF,
};

namespace input
{
void poll(void);
extern u16 cur;
extern u16 last;
extern bool eighthFrameOfHeld;
} // namespace input

#define IS_PRESSED(key) (input::cur & (key))
#define WAS_PRESSED(key) (((input::cur & (key)) != 0) && (input::cur & (key)) != (input::last & (key)))
#define WAS_PRESSED_PERIODIC(key) (WAS_PRESSED(key) || (((input::cur & (key)) != 0) && input::eighthFrameOfHeld))
