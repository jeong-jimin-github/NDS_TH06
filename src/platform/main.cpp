// th06ds entry point and frame loop.
//
// Define TH06DS_MSG_PROBE to start the stage's pre-boss conversation 200 frames
// into the stage, which is how the dialogue path gets exercised without playing
// well enough to reach the boss.
#include <fat.h>
#include <filesystem.h>
#include <nds.h>
#include <stdio.h>
#include <string.h>

#include "fx.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sound.h"
#include "platform/touchui.h"
#include "zun/anm.h"
#include "zun/anmidx.h"
#include "zun/ascii.h"
#include "zun/bullet.h"
#include "zun/effect.h"
#include "zun/enemy.h"
#include "zun/gameflow.h"
#include "zun/gamestate.h"
#include "zun/extras.h"
#include "zun/gui.h"
#include "zun/item.h"
#include "zun/msgfont.h"
#include "zun/msgvm.h"
#include "zun/player.h"
#include "zun/stage.h"

namespace
{

// TIMER0 free-runs at 33.51 MHz / 1024, so one 60 Hz frame is 545 ticks and a
// whole frame's cost fits in the 16-bit counter.
#define FRAME_TICKS 545

u16 s_tStart, s_tUpdate, s_tDraw;
u32 s_worstPercent;
int s_lastStrings;
u32 s_uiTick;

} // namespace

int main(void)
{
    // A console on bank H first, so a nitroFS failure is still reportable before
    // the real touch UI -- whose artwork lives in nitroFS -- can be brought up.
    // consoleDemoInit() is avoided deliberately: it claims bank C, which gfx::init
    // needs as texture memory.
    videoSetModeSub(MODE_0_2D);
    vramSetBankH(VRAM_H_SUB_BG);
    consoleInit(NULL, 0, BgType_Text4bpp, BgSize_T_256x256, 12, 1, false, true);
    iprintf("th06ds  loading...\n");

    if (!nitroFSInit(NULL))
    {
        iprintf("nitroFS init FAILED\n");
        while (1)
        {
            swiWaitForVBlank();
        }
    }

    gfx::init();
    g_AnmManager.Initialize();
    save::load();
    g_GameState.Initialize();
    g_GameState.highScore = save::data().highScore;
    g_MusicRoom.Load("nitro:/txt/music.db");
    g_Rng.Initialize(g_GameState.randomSeed);

    bool ok = true;
    ok &= g_AnmManager.LoadAnm(ANM_FILE_ASCII, "ascii", ANM_OFFSET_ASCII);
    ok &= g_Gui.Load();
    ok &= g_BulletManager.Load();
    ok &= g_Player.Load();
    ok &= g_EffectManager.Load();
    iprintf("core anm: %s\n", ok ? "ok" : "FAIL");

    g_Ascii.Initialize();
    msgfont::load("nitro:/ui/msgfont.ntx", "nitro:/ui/msgfont.idx");
    snd::init("nitro:/snd/sfx.bin");
    g_Flow.Initialize();
    snd::playBgm(1, true);

    touchui::init("nitro:/ui/bottom.nbg");

    TIMER0_DATA = 0;
    TIMER0_CR = TIMER_DIV_1024 | TIMER_ENABLE;

    while (1)
    {
        input::poll();
        // Replays drive the same simulation from recorded button words.
        if (g_Replay.playing && g_Flow.InGame())
        {
            input::last = input::cur;
            input::cur = g_Replay.Playback();
        }
        else if (g_Replay.recording && g_Flow.InGame())
        {
            g_Replay.Record(input::cur);
        }
        touchui::Button tap = touchui::update();
        if (tap == touchui::BTN_MUTE)
        {
            snd::setMuted(touchui::muted());
            if (!touchui::muted())
            {
                const int track = g_Flow.state == FLOW_MUSICROOM ? g_MusicRoom.selectedTrack :
                                  g_Flow.InGame() ? g_Stage.currentStage * 2 : 1;
                if (track > 0)
                {
                    snd::playBgm(track, true);
                }
            }
        }
        bool frozen = touchui::paused();

        s_tStart = TIMER0_DATA;

        // ---- update --------------------------------------------------------
        g_Flow.Update();
        bool inGame = g_Flow.InGame() || g_Flow.state == FLOW_STAGE_CLEAR;
        if (!frozen && inGame && !g_Flow.Busy())
        {
            g_Stage.Update();
            g_EnemyManager.Update();
            g_Player.Update();
            g_BulletManager.Update();
            g_ItemManager.Update();
            g_EffectManager.Update();
#ifdef TH06DS_MSG_PROBE
            // Temporary: fire the stage's pre-boss conversation early so the
            // dialogue path can be exercised without surviving to the boss.
            if (g_Stage.timer == 200)
            {
                g_Msg.Start(g_GameState.character * 10);
            }
#endif
            g_Msg.Update();
            g_Gui.Update();
            g_Ascii.UpdatePopups();
            g_GameState.TickScoreDisplay();
        }
        s_tUpdate = TIMER0_DATA;

        // ---- draw ----------------------------------------------------------
        gfx::beginFrame();

        if (inGame)
        {
            // Everything in the playfield is clipped to it by the viewport, the
            // same way the original masks with a D3D viewport.  Without this,
            // enemies and bullets that stray past x=384 draw over the HUD.
            gfx::beginPlayfield();
            g_Stage.Draw();
            g_EnemyManager.Draw();
            g_ItemManager.Draw();
            g_Player.Draw();
            g_BulletManager.Draw();
            g_EffectManager.Draw();
            g_Gui.DrawSpellcardEffect();
            // Score popups and dialogue belong to the world, so they are clipped
            // with it rather than spilling over the HUD.
            g_Ascii.DrawPopups();
            g_Msg.Draw();
            gfx::endPlayfield();

            g_Gui.Draw();
        }
        g_Flow.Draw();
        s_lastStrings = g_Ascii.numStrings; // DrawStrings clears the queue
        g_Ascii.DrawStrings();

        // HUD tiles can share an alpha texture with the emblem. Keep the HUD
        // draw order so the DS does not sort lower tiles over the glyphs.
        gfx::endFrame(inGame);
        s_tDraw = TIMER0_DATA;

        // ---- bottom-screen report -----------------------------------------
        if ((s_uiTick++ & 15) == 0)
        {
            u32 upd = (u16)(s_tUpdate - s_tStart);
            u32 drw = (u16)(s_tDraw - s_tUpdate);
            u32 pct = (upd + drw) * 100 / FRAME_TICKS;
            if (pct > s_worstPercent)
            {
                s_worstPercent = pct;
            }

            touchui::Status st;
            st.score = (i32)g_GameState.guiScore;
            st.lives = g_GameState.livesRemaining;
            st.bombs = g_GameState.bombsRemaining;
            st.power = g_GameState.currentPower;
            st.graze = g_GameState.grazeInStage;
            st.bullets = g_BulletManager.liveCount;
            st.quads = gfx::polysThisFrame();
            st.framePercent = (i32)pct;
            touchui::drawStatus(&st);

            char line[40];
            snprintf(line, sizeof(line), "st%d e%d bg%d m%d tex%luK", (int)g_Flow.state,
                     (int)g_EnemyManager.liveCount, (int)g_Stage.quadsDrawn, (int)g_Msg.currentScript,
                     (unsigned long)(gfx::textureBytesUsed() / 1024));
            touchui::message(line);
            (void)s_lastStrings;
        }

        snd::flush();
        swiWaitForVBlank();
        snd::bgmTick();
    }
    return 0;
}
