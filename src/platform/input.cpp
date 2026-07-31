#include "input.h"
#include "touchui.h"

#include <nds.h>

namespace input
{

u16 cur;
u16 last;
bool eighthFrameOfHeld;

namespace
{
int s_heldFrames;
}

void poll(void)
{
    scanKeys();
    u32 k = keysHeld();

    u16 b = 0;
    if (k & KEY_UP)
    {
        b |= TH_BUTTON_UP;
    }
    if (k & KEY_DOWN)
    {
        b |= TH_BUTTON_DOWN;
    }
    if (k & KEY_LEFT)
    {
        b |= TH_BUTTON_LEFT;
    }
    if (k & KEY_RIGHT)
    {
        b |= TH_BUTTON_RIGHT;
    }
    if (k & (KEY_A | KEY_Y))
    {
        b |= TH_BUTTON_SHOOT;
    }
    if (k & (KEY_B | KEY_X))
    {
        b |= TH_BUTTON_BOMB;
    }
    if ((k & KEY_R) || touchui::focusLatched())
    {
        b |= TH_BUTTON_FOCUS;
    }
    if (k & KEY_L)
    {
        b |= TH_BUTTON_SKIP;
    }
    if (k & KEY_START)
    {
        b |= TH_BUTTON_ENTER;
    }
    if (k & KEY_SELECT)
    {
        b |= TH_BUTTON_MENU;
    }
    if (touchui::held() == touchui::BTN_BOMB)
    {
        b |= TH_BUTTON_BOMB;
    }

    last = cur;
    cur = b;

    // Menu auto-repeat: EoSD re-fires a held direction every 8th frame after an
    // initial delay.
    if (b & TH_BUTTON_DIRECTION)
    {
        s_heldFrames++;
    }
    else
    {
        s_heldFrames = 0;
    }
    eighthFrameOfHeld = (s_heldFrames > 20) && ((s_heldFrames & 7) == 0);
}

} // namespace input
