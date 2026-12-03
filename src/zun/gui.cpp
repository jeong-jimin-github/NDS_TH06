#include "gui.h"

#include "anmidx.h"
#include "ascii.h"
#include "gamestate.h"
#include "platform/gfx.h"

#include <string.h>

Gui g_Gui;

// Layer depths.  libnds' glOrthof32 negates the z axis (its m[2][2] is -2/(f-n)),
// so in this projection a *larger* z is nearer.  The HUD therefore takes z above
// the 0.05 .. 0.5 range gameplay uses, and each layer gets its own value: the
// depth test is "less than", so two layers sharing a z reject each other and the
// one drawn first wins.
//
// Depths are only expressible to 1/16 of a game unit: vertices go to the 3D core
// as v16, and gfx.h converts with `fx >> 8`, so any two z values closer than
// fx::raw(256) land on the *same* vertex depth and the layering silently stops
// working.  GUI_Z_STEP is that quantum, and the layers are spaced far enough
// apart to leave room for sub-steps inside one layer.
#define GUI_Z_FRAME fx(1.0f)
#define GUI_Z_PLATE fx(1.1f)
#define GUI_Z_ICON fx(1.5f)
#define GUI_Z_TEXT fx(1.7f)
#define GUI_Z_STEP fx::raw(256)
// The corner emblem overlaps the panel fill and itself, so it gets its own band
// of six depth steps above the icons and below the text.
#define GUI_Z_EMBLEM fx(1.55f)

bool Gui::Load(void)
{
    if (!g_AnmManager.LoadAnm(ANM_FILE_FRONT, "front", ANM_OFFSET_FRONT))
    {
        return false;
    }
    Reset();
    return true;
}

void Gui::Reset(void)
{
    for (int i = 0; i < GUI_NUM_VMS; i++)
    {
        g_AnmManager.SetAndExecuteScriptIdx(&vms[i], ANM_OFFSET_FRONT + i);
    }
    g_AnmManager.SetAndExecuteScriptIdx(&bossHealthVm, ANM_OFFSET_FRONT + 21);
    bossPresent = false;
    bossHealth = fx(0);
    bossLives = 0;
    spellcardSeconds = 0;
    bossUiAlpha = 255;
    showLives = showBombs = showPower = showGraze = showPoint = 2;
}

void Gui::Update(void)
{
    for (int i = 0; i < GUI_NUM_VMS; i++)
    {
        g_AnmManager.ExecuteScript(&vms[i]);
    }
    g_AnmManager.ExecuteScript(&bossHealthVm);
    if (spellcardWipe > 0)
    {
        spellcardWipe--;
    }
}

// Drawn inside the playfield pass so the wipe is clipped like the world is.
void Gui::DrawSpellcardEffect(void)
{
    if (spellcardWipe <= 0)
    {
        return;
    }
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);
    // An expanding ring of horizontal bands radiating from the caster, fading
    // out over the effect's 90 frames.
    i32 t = 90 - spellcardWipe;
    fx radius = fx(t) * fx(7);
    u32 alpha = (u32)(spellcardWipe * 110 / 90);

    for (int i = 0; i < 6; i++)
    {
        fx r = radius - fx(i * 26);
        if (r <= fx(0))
        {
            continue;
        }
        fx y0 = spellcardOrigin.y - r;
        fx y1 = spellcardOrigin.y + r;
        if (y1 < fx(0) || y0 > fx(GAME_REGION_HEIGHT))
        {
            continue;
        }
        u32 a = alpha > (u32)(i * 12) ? alpha - (u32)(i * 12) : 0;
        gfx::drawRect(ox, oy + y0, ox + fx(GAME_REGION_WIDTH), oy + y0 + fx(8), fx(0.45f), (a << 24) | 0xFF80C0,
                      gfx::BLEND_ADDITIVE);
        gfx::drawRect(ox, oy + y1 - fx(8), ox + fx(GAME_REGION_WIDTH), oy + y1, fx(0.45f), (a << 24) | 0xFF80C0,
                      gfx::BLEND_ADDITIVE);
    }
}

void Gui::Draw(void)
{
    AnmVm *vm;

    // ---- frame: left gutter, right panel, top and bottom rails -------------
    // vms[6] tiles the 32x32 border/panel fill.  The playfield occupies
    // x 32..416, so the left gutter is one column and the panel is the block
    // from x=416 rightwards.
    vm = &vms[6];
    for (int y = 0; y < 464; y += 32)
    {
        vm->pos = fxVec3(fx(0), fx(y), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    for (int x = 416; x < 624; x += 32)
    {
        for (int y = 0; y < 464; y += 32)
        {
            // The bottom row starts at y=432 and clips the emblem's lower
            // kanji on the DS. Leave the few tiles directly beneath it out.
            if (y == 448 && x <= 512)
            {
                continue;
            }
            vm->pos = fxVec3(fx(x), fx(y), GUI_Z_FRAME);
            g_AnmManager.DrawNoRotation(vm);
        }
    }
    vm = &vms[7];
    for (int x = 32; x < 416; x += 32)
    {
        vm->pos = fxVec3(fx(x), fx(0), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    vm = &vms[8];
    for (int x = 32; x < 416; x += 32)
    {
        vm->pos = fxVec3(fx(x), fx(464), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }

    // ---- corner emblem and field labels -----------------------------------
    // The emblem scripts set z themselves (the ring at 0.1, the kanji at 0),
    // which would leave them behind the panel tiles now that the HUD sorts in
    // front of gameplay.  Each element needs its *own* z though: the ring is a
    // 128x128 sprite that the five kanji sit on top of, and with the depth test
    // being "less than", giving them all one z made the ring reject every kanji
    // it overlapped -- which is what turned 東方魔郷 into grey blocks while the
    // 紅 in the ring's hole survived.  The draw order here is ZUN's
    // (Gui::DrawGameScene), so stepping z along it puts each sprite in front of
    // the one before.
    static const u8 kEmblemOrder[6] = {5, 0, 1, 3, 4, 2};
    for (int i = 0; i < 6; i++)
    {
        // The emblem sits on the panel fill, whose 32x32 tiles cover the same
        // corner, so it needs a depth in front of them -- and the tiles are
        // opaque, so "in front" has to be a whole vertex-depth unit, not the
        // fraction that gets rounded away by `fx >> 8`.  The ring is drawn first
        // and the five kanji step forward over it in ZUN's own order.
        vms[kEmblemOrder[i]].pos.z = GUI_Z_EMBLEM + GUI_Z_STEP * fx(i);
        g_AnmManager.Draw(&vms[kEmblemOrder[i]]);
    }
    for (int i = 9; i <= 15; i++)
    {
        // The label scripts position themselves but leave z at 0, which would
        // put them behind gameplay sprites.  They do not overlap each other, so
        // one shared depth is fine here.
        vms[i].pos.z = GUI_Z_ICON;
        g_AnmManager.DrawNoRotation(&vms[i]);
    }

    // ---- value back plates -------------------------------------------------
    // The 144x16 plate sits behind each readout; the original only redraws the
    // volatile ones while their reveal counter is live.
    vm = &vms[22];
    const fx plateX = fx(496);
#define GUI_Z_FRAME GUI_Z_PLATE
    vm->pos = fxVec3(plateX, fx(58), GUI_Z_FRAME);
    g_AnmManager.DrawNoRotation(vm);
    vm->pos = fxVec3(plateX, fx(82), GUI_Z_FRAME);
    g_AnmManager.DrawNoRotation(vm);
    if (showLives)
    {
        vm->pos = fxVec3(plateX, fx(122), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    if (showBombs)
    {
        vm->pos = fxVec3(plateX, fx(146), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    if (showPower)
    {
        vm->pos = fxVec3(plateX, fx(186), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    if (showGraze)
    {
        vm->pos = fxVec3(plateX, fx(206), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    if (showPoint)
    {
        vm->pos = fxVec3(plateX, fx(226), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    vm->pos = fxVec3(fx(488), fx(464), GUI_Z_FRAME);
    g_AnmManager.DrawNoRotation(vm);
    vm->pos = fxVec3(fx(0), fx(464), GUI_Z_FRAME);
    g_AnmManager.DrawNoRotation(vm);

    // ---- lives and bombs ---------------------------------------------------
#undef GUI_Z_FRAME
#define GUI_Z_FRAME GUI_Z_ICON
    vm = &vms[16];
    for (int i = 0; i < g_GameState.livesRemaining; i++)
    {
        vm->pos = fxVec3(fx(496 + i * 16), fx(122), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }
    vm = &vms[17];
    for (int i = 0; i < g_GameState.bombsRemaining; i++)
    {
        vm->pos = fxVec3(fx(496 + i * 16), fx(146), GUI_Z_FRAME);
        g_AnmManager.DrawNoRotation(vm);
    }

    // ---- power bar ---------------------------------------------------------
    // The original draws an untextured gradient quad from x=496 to 496+power.
    if (g_GameState.currentPower > 0)
    {
        gfx::drawRectGradient(fx(496), fx(186), fx(496 + g_GameState.currentPower), fx(202), GUI_Z_ICON, 0xFFE0E0E0,
                              0xFF80E0E0);
        if (g_GameState.currentPower >= 128)
        {
            vm = &vms[18];
            vm->pos = fxVec3(fx(496), fx(186), GUI_Z_TEXT);
            g_AnmManager.DrawNoRotation(vm);
        }
    }
    if (g_GameState.currentPower < 128)
    {
        fxVec3 p(fx(496), fx(186), GUI_Z_TEXT);
        g_Ascii.AddFormat(&p, "%d", (int)g_GameState.currentPower);
    }

    // ---- numbers -----------------------------------------------------------
    {
        fxVec3 p(fx(496), fx(82), GUI_Z_TEXT);
        g_Ascii.AddFormat(&p, "%.9d", (int)g_GameState.guiScore);
        p = fxVec3(fx(496), fx(58), GUI_Z_TEXT);
        g_Ascii.AddFormat(&p, "%.9d", (int)g_GameState.highScore);
        if (showGraze)
        {
            p = fxVec3(fx(496), fx(206), GUI_Z_TEXT);
            g_Ascii.AddFormat(&p, "%d", (int)g_GameState.grazeInStage);
        }
        if (showPoint)
        {
            p = fxVec3(fx(496), fx(226), GUI_Z_TEXT);
            g_Ascii.AddFormat(&p, "%d", (int)g_GameState.pointItemsCollectedInStage);
        }
    }

    // ---- boss health bar and spellcard timer -------------------------------
    if (bossPresent)
    {
        g_AnmManager.DrawNoRotation(&vms[19]);
        AnmVm *bar = &bossHealthVm;
        bar->flags |= AnmVmFlag_AnchorLeft | AnmVmFlag_AnchorTop;
        // Sprite 13 is 14 px wide; scaling it to 288 px spans the playfield.
        bar->scaleX = (bossHealth * fx(288)) / fx(14);
        bar->pos = fxVec3(fx(96), fx(24), GUI_Z_ICON);
        g_AnmManager.DrawNoRotation(bar);

        fxVec3 p(fx(80), fx(16), GUI_Z_TEXT);
        g_Ascii.SetColor((bossUiAlpha << 24) | 0xFFFF80);
        g_Ascii.AddFormat(&p, "%d", (int)bossLives);

        u32 timerColor;
        if (spellcardSeconds >= 20)
        {
            timerColor = 0xFFFFFF;
        }
        else if (spellcardSeconds >= 10)
        {
            timerColor = 0xFFFF80;
        }
        else if (spellcardSeconds >= 5)
        {
            timerColor = 0xFFC080;
        }
        else
        {
            timerColor = 0xFF8080;
        }
        int shown = spellcardSeconds > 99 ? 99 : spellcardSeconds;
        p = fxVec3(fx(384), fx(16), GUI_Z_TEXT);
        g_Ascii.SetColor((bossUiAlpha << 24) | timerColor);
        g_Ascii.AddFormat(&p, "%.2d", shown);
        g_Ascii.SetColor(0xFFFFFFFF);
    }

    if (showLives)
    {
        showLives--;
    }
    if (showBombs)
    {
        showBombs--;
    }
    if (showPower)
    {
        showPower--;
    }
    if (showGraze)
    {
        showGraze--;
    }
    if (showPoint)
    {
        showPoint--;
    }
}
