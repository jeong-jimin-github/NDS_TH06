// Bottom-screen touch UI for the NDS port.
//
// The sub engine is limited to VRAM bank H (32 KiB) here, because banks A-D are
// all committed to 3D texture memory.  Inside that budget:
//
//   BG3  tileBase 0 (0 KiB)   static UI artwork, 4bpp, ~11.5 KiB of tiles
//        mapBase  6 (12 KiB)  32x24 screen entries, palette bank 1
//   BG0  tileBase 1 (16 KiB)  console font, 8 KiB
//        mapBase 12 (24 KiB)  32x24 screen entries, palette bank 0
//
// The UI artwork deliberately uses palette bank 1 so that libnds' console can own
// bank 0 without either clobbering the other.
#pragma once

#include "fx.h"

namespace touchui
{

enum Button
{
    BTN_NONE = -1,
    BTN_BOMB = 0,
    BTN_FOCUS = 1,
    BTN_PAUSE = 2,
    BTN_MUTE = 3,
    BTN_COUNT = 4,
};

bool init(const char *nbgPath);

// Call once per frame, after scanKeys().  Returns the button pressed this frame,
// or BTN_NONE.  held() reports the button currently under the stylus.
Button update(void);
Button held(void);

// Values shown in the STATUS panel.  Anything the caller has not computed yet can
// be passed as -1 to blank the row.
struct Status
{
    i32 score;
    i32 lives;
    i32 bombs;
    i32 power;
    i32 graze;
    i32 bullets;
    i32 quads;
    i32 framePercent;
};

void drawStatus(const Status *s);
void message(const char *text);

bool focusLatched(void);
bool paused(void);
bool muted(void);

} // namespace touchui
