// The HUD "back plate": EoSD's front.anm frame, side panel and score readouts.
//
// front.anm holds 25 scripts.  Their roles, from Gui::DrawGameScene:
//
//   0-5   the rotating emblem in the bottom-right corner
//   6     32x32 panel/border fill tile
//   7     32x16 top border tile
//   8     32x16 bottom border tile
//   9-15  the Score / HiScore / Player / Bomb / Power / Graze / Point labels,
//         each of which positions itself via its own script
//   16    life icon        17  bomb icon        18  "MAX" power marker
//   19    boss name banner 21  boss health bar
//   22    144x16 value back plate, drawn behind every number field
//   23-24 spellcard name backgrounds
#pragma once

#include "anm.h"
#include "fx.h"

#define GUI_NUM_VMS 25

struct Gui
{
    AnmVm vms[GUI_NUM_VMS];
    AnmVm bossHealthVm;

    // Reveal counters: EoSD redraws a field for two frames after it changes.
    u8 showLives, showBombs, showPower, showGraze, showPoint;

    bool bossPresent;
    fx bossHealth;      // 0..1
    i32 bossLives;
    i32 spellcardSeconds;
    u32 bossUiAlpha;

    // Spellcard declaration: a sweeping wipe plus the card name banner, the
    // stand-in for ScreenEffect's background transition.
    i32 spellcardWipe;
    fxVec3 spellcardOrigin;
    void StartSpellcardEffect(const fxVec3 *origin)
    {
        spellcardWipe = 90;
        spellcardOrigin = *origin;
    }

    bool Load(void);
    void Reset(void);
    void Update(void);
    void DrawSpellcardEffect(void);
    void Draw(void);

    void SetBossHealth(fx v)
    {
        bossHealth = v;
    }
    void MarkLivesDirty(void)
    {
        showLives = 2;
    }
    void MarkBombsDirty(void)
    {
        showBombs = 2;
    }
    void MarkPowerDirty(void)
    {
        showPower = 2;
    }
    void MarkGrazeDirty(void)
    {
        showGraze = 2;
    }
    void MarkPointDirty(void)
    {
        showPoint = 2;
    }
};

extern Gui g_Gui;
