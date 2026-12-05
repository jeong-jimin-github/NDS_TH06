#include "gameflow.h"

#include "anm.h"
#include "anmidx.h"
#include "ascii.h"
#include "bullet.h"
#include "effect.h"
#include "enemy.h"
#include "extras.h"
#include "gamestate.h"
#include "gui.h"
#include "item.h"
#include "msgfont.h"
#include "msgvm.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sound.h"
#include "player.h"
#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameFlow g_Flow;

#define FLOW_Z fx(3.0f)      // in front of everything, HUD included
#define BACKDROP_Z fx(-4.0f) // behind everything

static const char *const kCharacterNames[4] = {
    "REIMU  A   HOMING AMULET",
    "REIMU  B   PERSUASION NEEDLE",
    "MARISA A   ILLUSION LASER",
    "MARISA B   STARDUST REVERIE",
};
static const char *const kDifficultyNames[4] = {"EASY", "NORMAL", "HARD", "LUNATIC"};
static const char *const kScoreNames[4] = {"REIMU A", "REIMU B", "MARISA A", "MARISA B"};

namespace
{
// The title and enemy sheets share indices on PC. Keep the logo in its own
// range so a return from gameplay cannot replace sprites still owned by a stage.
constexpr int TITLE_LOGO_BASE = 0x740;
constexpr int TITLE_LOGO_FIRST_SCRIPTS = ANM_OFFSET_TITLE03 - ANM_OFFSET_TITLE02;
constexpr int TITLE_LOGO_SCRIPT_COUNT = ANM_OFFSET_TITLE04 - ANM_OFFSET_TITLE02;
constexpr int TITLE_LOGO_INTRO = 1;
constexpr int TITLE_LOGO_MENU = 2;
AnmVm s_titleLogo[TITLE_LOGO_SCRIPT_COUNT];

void setTitleLogoScene(int scene)
{
    for (AnmVm &vm : s_titleLogo)
    {
        vm.pendingInterrupt = scene;
    }
}

void releaseTitleLogo()
{
    g_AnmManager.ReleaseAnm(ANM_FILE_TITLE02);
    g_AnmManager.ReleaseAnm(ANM_FILE_TITLE03);
    for (AnmVm &vm : s_titleLogo)
    {
        vm = {};
    }
}

void startTitleLogo()
{
    for (int i = 0; i < TITLE_LOGO_SCRIPT_COUNT; ++i)
    {
        const int script = TITLE_LOGO_BASE + i;
        if (g_AnmManager.scripts[script])
        {
            s_titleLogo[i] = {};
            g_AnmManager.ExecuteAnmIdx(&s_titleLogo[i], script);
            s_titleLogo[i].flags &= ~AnmVmFlag_Visible;
            s_titleLogo[i].pendingInterrupt = TITLE_LOGO_INTRO;
        }
    }
}

void loadTitleLogo()
{
    if (g_AnmManager.LoadAnm(ANM_FILE_TITLE02, "title02", TITLE_LOGO_BASE) &&
        g_AnmManager.LoadAnm(ANM_FILE_TITLE03, "title03", TITLE_LOGO_BASE + TITLE_LOGO_FIRST_SCRIPTS))
    {
        startTitleLogo();
    }
    else
    {
        releaseTitleLogo();
    }
}

bool drawTitleLogo(bool compact)
{
    bool drewLogo = false;
    for (int i = 0; i < TITLE_LOGO_SCRIPT_COUNT; ++i)
    {
        AnmVm vm = s_titleLogo[i];
        if (!vm.sprite || !(vm.flags & AnmVmFlag_Visible) || !(vm.flags & AnmVmFlag_Flag1) || !(vm.color >> 24))
        {
            continue;
        }
        vm.pos.x += vm.posOffset.x;
        vm.pos.y += vm.posOffset.y;
        // Leave the right half of the DS screen for the menu.
        if (compact)
        {
            constexpr fx scale(0.45f);
            vm.pos.x = (vm.pos.x - fx(GAME_W / 2)) * scale + fx(155);
            vm.pos.y = (vm.pos.y - fx(GAME_H / 2)) * scale + fx(240);
            vm.scaleX *= scale;
            vm.scaleY *= scale;
        }
        vm.pos.z = FLOW_Z - fx(0.5f) + fx::raw(i * 256);
        g_AnmManager.Draw(&vm);
        drewLogo = true;
    }
    return drewLogo;
}
} // namespace

void GameFlow::Initialize(void)
{
    memset(this, 0, sizeof(*this));
    backdropTex = -1;
    state = FLOW_TITLE;
    SetBackdrop("title00");
    FadeTo(FLOW_TITLE, 30, 0x000000);
    fadeDir = -1;
    fadeAlpha = 255;
}

void GameFlow::SetBackdrop(const char *name)
{
    if (backdropName && name && strcmp(backdropName, name) == 0)
    {
        return;
    }
    ReleaseBackdrop();
    if (!name)
    {
        return;
    }
    char path[64];
    snprintf(path, sizeof(path), "nitro:/bg/%s.ntx", name);
    backdropTex = gfx::loadNtx(path, &backdropCount);
    backdropName = name;
    if (strcmp(name, "title00") == 0)
    {
        loadTitleLogo();
    }
}

void GameFlow::ReleaseBackdrop(void)
{
    if (backdropName && strcmp(backdropName, "title00") == 0)
    {
        releaseTitleLogo();
    }
    if (backdropTex > 0)
    {
        gfx::freeNtxRange(backdropTex, backdropCount);
    }
    backdropTex = -1;
    backdropCount = 0;
    backdropName = NULL;
}

void GameFlow::FadeTo(FlowState next, i32 frames, u32 color)
{
    pendingState = next;
    fadeDir = 1;
    fadeSpeed = frames > 0 ? (255 / frames + 1) : 255;
    fadeColor = color;
}

void GameFlow::StartStage(int stage)
{
    ReleaseBackdrop();
    g_Msg.LoadStage(stage);
    if (!g_Stage.Load(stage) || !g_EnemyManager.LoadStage(stage))
    {
        state = FLOW_TITLE;
        SetBackdrop("title00");
        return;
    }
    g_GameState.currentStage = stage;
    g_GameState.InitializeStage();
    g_Gui.Reset();
    g_Player.Reset();
    g_BulletManager.Reset();
    g_ItemManager.Reset();
    g_EffectManager.Reset();
    g_Ascii.Clear();
    save::unlockMusic(stage * 2);
    if (mode != MODE_REPLAY && stage == 1)
    {
        g_Replay.StartRecording();
    }
    snd::playBgm(stage * 2, true);
    state = FLOW_PLAYING;
}

void GameFlow::Update(void)
{
    timer++;

    // ---- fade --------------------------------------------------------------
    if (fadeDir > 0)
    {
        fadeAlpha += fadeSpeed;
        if (fadeAlpha >= 255)
        {
            fadeAlpha = 255;
            fadeDir = -1;
            // The transition happens at full opacity.
            switch (pendingState)
            {
            case FLOW_LOADING:
                StartStage(g_GameState.currentStage > 0 ? g_GameState.currentStage : 1);
                break;
            case FLOW_TITLE:
                ReleaseBackdrop();
                SetBackdrop("title00");
                state = FLOW_TITLE;
                snd::playBgm(1, true);
                break;
            case FLOW_CHARSELECT:
                ReleaseBackdrop();
                SetBackdrop("select00");
                state = FLOW_CHARSELECT;
                break;
            case FLOW_GAME_OVER:
            case FLOW_ALL_CLEAR:
                ReleaseBackdrop();
                SetBackdrop("result");
                state = pendingState;
                break;
            default:
                state = pendingState;
                break;
            }
            timer = 0;
            cursor = 0;
        }
        return;
    }
    if (fadeDir < 0)
    {
        fadeAlpha -= fadeSpeed;
        if (fadeAlpha <= 0)
        {
            fadeAlpha = 0;
            fadeDir = 0;
        }
    }

    if (state == FLOW_TITLE || state == FLOW_MAINMENU)
    {
        for (AnmVm &vm : s_titleLogo)
        {
            g_AnmManager.ExecuteScript(&vm);
        }
    }

    // ---- state machine -----------------------------------------------------
    switch (state)
    {
    case FLOW_TITLE:
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            snd::queue(SFX_MENU_OK);
            state = FLOW_MAINMENU;
            cursor = 0;
            setTitleLogoScene(TITLE_LOGO_MENU);
        }
        break;

    case FLOW_MAINMENU:
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
        {
            cursor = (cursor + ((cursor == MODE_PRACTICE && !save::data().extraUnlocked) ? -2 : -1) +
                      MODE_COUNT) % MODE_COUNT;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
        {
            cursor = (cursor + ((cursor == MODE_NORMAL && !save::data().extraUnlocked) ? 2 : 1)) % MODE_COUNT;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            mode = (PlayMode)cursor;
            snd::queue(SFX_MENU_OK);
            switch (mode)
            {
            case MODE_MUSIC:
                g_MusicRoom.Enter();
                state = FLOW_MUSICROOM;
                break;
            case MODE_REPLAY:
                cursor = 0;
                state = FLOW_REPLAYMENU;
                break;
            case MODE_SCORES:
                state = FLOW_SCORES;
                break;
            case MODE_OPTIONS:
                state = FLOW_OPTIONS;
                break;
            case MODE_QUIT:
                state = FLOW_QUIT;
                break;
            default:
                FadeTo(FLOW_CHARSELECT, 20, 0x000000);
                break;
            }
        }
        else if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            cursor = MODE_QUIT;
        }
        break;

    case FLOW_QUIT:
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            snd::stopBgm();
            exit(0);
        }
        [[fallthrough]];
    case FLOW_OPTIONS:
    case FLOW_SCORES:
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            state = FLOW_MAINMENU;
        }
        else if (state == FLOW_OPTIONS && (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER)))
        {
            snd::setMuted(!snd::muted());
            if (!snd::muted())
            {
                snd::playBgm(1, true);
                snd::queue(SFX_MENU_OK);
            }
        }
        break;

    case FLOW_MUSICROOM:
        g_MusicRoom.Update();
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            snd::playBgm(1, true);
            state = FLOW_MAINMENU;
            cursor = (i32)MODE_MUSIC;
        }
        break;

    case FLOW_REPLAYMENU:
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
        {
            cursor = (cursor + 3) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
        {
            cursor = (cursor + 1) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            if (g_Replay.Load(cursor))
            {
                g_GameState.Initialize();
                g_GameState.character = g_Replay.character;
                g_GameState.shotType = g_Replay.shotType;
                g_GameState.difficulty = (Difficulty)g_Replay.difficulty;
                g_GameState.currentStage = g_Replay.stage;
                g_GameState.randomSeed = g_Replay.seed;
                g_Player.Load();
                mode = MODE_REPLAY;
                snd::queue(SFX_MENU_OK);
                FadeTo(FLOW_LOADING, 20, 0x000000);
            }
            else
            {
                snd::queue(SFX_MENU_CANCEL);
            }
        }
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            state = FLOW_MAINMENU;
            cursor = (i32)MODE_REPLAY;
        }
        break;

    case FLOW_ENDING:
        g_Ending.Update();
        if (g_Ending.Finished())
        {
            g_Ending.Unload();
            FadeTo(FLOW_ALL_CLEAR, 40, 0x000000);
        }
        break;

    case FLOW_STAGESELECT:
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
        {
            cursor = (cursor + 5) % 6;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
        {
            cursor = (cursor + 1) % 6;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            practiceStage = cursor + 1;
            g_GameState.currentStage = practiceStage;
            g_GameState.isInPracticeMode = true;
            snd::queue(SFX_MENU_OK);
            FadeTo(FLOW_LOADING, 20, 0x000000);
        }
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            state = FLOW_DIFFICULTY;
            cursor = (i32)g_GameState.difficulty;
        }
        break;

    case FLOW_CHARSELECT:
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
        {
            cursor = (cursor + 3) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
        {
            cursor = (cursor + 1) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            g_GameState.character = (u8)(cursor >> 1);
            g_GameState.shotType = (u8)(cursor & 1);
            g_Player.Load();
            snd::queue(SFX_MENU_OK);
            if (mode == MODE_EXTRA)
            {
                // Extra has no difficulty choice and always starts on stage 7.
                g_GameState.Initialize();
                g_GameState.difficulty = DIFF_EXTRA;
                g_GameState.currentStage = 7;
                FadeTo(FLOW_LOADING, 20, 0x000000);
            }
            else
            {
                state = FLOW_DIFFICULTY;
                cursor = 1;
            }
        }
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            SetBackdrop("title00");
            setTitleLogoScene(TITLE_LOGO_MENU);
            state = FLOW_MAINMENU;
            cursor = (i32)mode;
        }
        break;

    case FLOW_DIFFICULTY:
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
        {
            cursor = (cursor + 3) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
        {
            cursor = (cursor + 1) & 3;
            snd::queue(SFX_MENU_MOVE);
        }
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            u8 ch = g_GameState.character, sh = g_GameState.shotType;
            g_GameState.Initialize();
            g_GameState.character = ch;
            g_GameState.shotType = sh;
            g_GameState.difficulty = (Difficulty)cursor;
            snd::queue(SFX_MENU_OK);
            if (mode == MODE_PRACTICE)
            {
                state = FLOW_STAGESELECT;
                cursor = 0;
            }
            else
            {
                g_GameState.currentStage = 1;
                FadeTo(FLOW_LOADING, 20, 0x000000);
            }
        }
        if (WAS_PRESSED(TH_BUTTON_BOMB))
        {
            snd::queue(SFX_MENU_CANCEL);
            state = FLOW_CHARSELECT;
            cursor = 0;
        }
        break;

    case FLOW_PLAYING:
        // Stage clear: the timeline has run out and nothing is left alive.
        if (g_Stage.TimelineFinished() && g_EnemyManager.liveCount == 0 && g_BulletManager.liveCount == 0)
        {
            state = FLOW_STAGE_CLEAR;
            timer = 0;
        }
        // Game over: no lives left and the player has finished dying.
        if (g_GameState.livesRemaining <= 0 && g_Player.playerState == PLAYER_STATE_DEAD &&
            g_Player.respawnTimer == 0)
        {
            snd::stopBgm();
            FadeTo(FLOW_GAME_OVER, 40, 0x000000);
        }
        break;

    case FLOW_STAGE_CLEAR:
        if (timer == 1)
        {
            g_BulletManager.RemoveAllBullets(true);
        }
        if (timer > 120)
        {
            // Practice runs one stage; Extra is a single stage too.
            if (mode != MODE_NORMAL || g_GameState.currentStage >= 6)
            {
                g_GameState.isGameCompleted = (mode == MODE_NORMAL);
                if (g_Replay.recording)
                {
                    g_Replay.StopRecording();
                    g_Replay.Save(0);
                }
                if (mode == MODE_NORMAL)
                {
                    // A full clear unlocks Extra, records the score and rolls
                    // the ending for the character that finished.
                    save::noteClear(GameState::CharacterShotType(), (int)g_GameState.difficulty,
                                    g_GameState.score);
                    for (int s = 1; s <= 6; s++)
                    {
                        save::unlockPractice(s);
                    }
                    for (int t = 1; t <= SAVE_TRACKS; t++)
                    {
                        save::unlockMusic(t);
                    }
                    ReleaseBackdrop();
                    static const char *const kEndings[4] = {"end00", "end01", "end10", "end11"};
                    if (g_Ending.Start(kEndings[GameState::CharacterShotType() & 3]))
                    {
                        state = FLOW_ENDING;
                        timer = 0;
                        break;
                    }
                }
                FadeTo(FLOW_ALL_CLEAR, 40, 0xFFFFFF);
            }
            else
            {
                g_GameState.currentStage++;
                FadeTo(FLOW_LOADING, 40, 0x000000);
            }
        }
        break;

    case FLOW_GAME_OVER:
    case FLOW_ALL_CLEAR:
        if (timer > 60 && (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER)))
        {
            snd::queue(SFX_MENU_OK);
            FadeTo(FLOW_TITLE, 30, 0x000000);
        }
        break;

    default:
        break;
    }
}

namespace
{

void drawBackdrop(int tex)
{
    if (tex <= 0)
    {
        return;
    }
    const gfx::TexSlot *sl = gfx::slot(tex);
    if (!sl)
    {
        return;
    }
    // The converted backdrops are 256 wide with the real height in the first
    // rows; stretch that across the whole 640x480 game space.
    fx xs[4] = {fx(0), fx(GAME_W), fx(0), fx(GAME_W)};
    fx ys[4] = {fx(0), fx(0), fx(GAME_H), fx(GAME_H)};
    gfx::drawSprite(tex, xs, ys, BACKDROP_Z, 0, 0, 256, 192, 0xFFFFFFFF, gfx::BLEND_NORMAL, false, false);
}

void drawText(const char *s, int x, int y, int size, u32 color, bool centered = false)
{
    const int advance = size * 2 / 3;
    const fx width = fx((int)strlen(s) * advance);
    fx left = centered ? fx(x) - width / fx(2) : fx(x);
    if (msgfont::ready())
    {
        msgfont::draw(s, left, fx(y), FLOW_Z, fx(size), color, advance);
        return;
    }
    const fxVec3 p(left, fx(y), FLOW_Z);
    g_Ascii.SetColor(color);
    g_Ascii.SetScale(fx(advance) / fx(ASCII_CHAR_W), fx(size) / fx(ASCII_LINE_H));
    g_Ascii.AddString(&p, s);
    g_Ascii.SetScale(fx(1), fx(1));
    g_Ascii.SetColor(0xFFFFFFFF);
}

void centreText(const char *s, int y, u32 color, int size = 25)
{
    drawText(s, GAME_W / 2, y, size, color, true);
}

void drawTextPanel(int left, int top, int right, int bottom, u32 color = 0xFF211A2A)
{
    gfx::drawRect(fx(left), fx(top), fx(right), fx(bottom), FLOW_Z - fx(0.25f), color, gfx::BLEND_NORMAL);
}

} // namespace

void GameFlow::Draw(void)
{
    switch (state)
    {
    case FLOW_TITLE:
        drawBackdrop(backdropTex);
        if (!drawTitleLogo(false))
        {
            centreText("THE EMBODIMENT OF SCARLET DEVIL", 300, 0xFFFFFFFF);
            centreText("NINTENDO DS PORT", 330, 0xFFC0C0FF);
        }
        drawTextPanel(160, 390, 480, 440);
        centreText("PRESS A TO START", 400, 0xFFFFE080, 30);
        break;

    case FLOW_MAINMENU:
    {
        drawBackdrop(backdropTex);
        static const char *const kModes[MODE_COUNT] = {
            "START", "EXTRA START", "PRACTICE START", "REPLAY", "SCORES", "MUSIC ROOM", "OPTIONS", "QUIT",
        };
        if (!drawTitleLogo(true))
        {
            drawTextPanel(20, 206, 290, 264);
            drawText("TOUHOU 06", 155, 215, 30, 0xFFFFFFFF, true);
        }
        drawTextPanel(300, 45, 625, 458);
        for (int i = 0; i < MODE_COUNT; i++)
        {
            const int y = 60 + i * 45;
            const bool locked = i == MODE_EXTRA && !save::data().extraUnlocked;
            u32 color = locked ? 0xFFB2A6BD : 0xFFFFFFFF;
            if (i == cursor)
            {
                gfx::drawRect(fx(305), fx(y - 4), fx(620), fx(y + 33), FLOW_Z - fx(0.125f),
                              0xFF5B364D, gfx::BLEND_NORMAL);
                color = 0xFFFFE080;
                drawText(">", 310, y, 30, color);
            }
            drawText(kModes[i], 335, y, 30, color);
        }
        drawText("A: SELECT  B: QUIT", 315, 425, 25, 0xFFF3DDEA);
        break;
    }

    case FLOW_SCORES:
        drawBackdrop(backdropTex);
        drawTextPanel(84, 82, 556, 450);
        centreText("SCORES", 105, 0xFFFFE080, 35);
        for (int i = 0; i < 4; i++)
        {
            char row[32];
            snprintf(row, sizeof(row), "%-9s %10lu", kScoreNames[i], (unsigned long)save::data().bestPerCharacter[i]);
            centreText(row, 175 + i * 45, 0xFFFFFFFF, 30);
        }
        centreText("B: BACK", 407, 0xFFF3DDEA);
        break;

    case FLOW_OPTIONS:
        drawBackdrop(backdropTex);
        drawTextPanel(94, 122, 546, 392);
        centreText("OPTIONS", 145, 0xFFFFE080, 35);
        centreText(snd::muted() ? "SOUND: OFF" : "SOUND: ON", 230, 0xFFFFFFFF, 30);
        centreText("A: TOGGLE   B: BACK", 343, 0xFFF3DDEA);
        break;

    case FLOW_QUIT:
        drawBackdrop(backdropTex);
        drawTextPanel(94, 122, 546, 392);
        centreText("QUIT GAME?", 185, 0xFFFFE080, 35);
        centreText("A: QUIT   B: BACK", 309, 0xFFF3DDEA);
        break;

    case FLOW_REPLAYMENU:
    {
        drawBackdrop(backdropTex);
        drawTextPanel(80, 100, 560, 460);
        centreText("REPLAY", 120, 0xFFFFFFFF);
        for (int i = 0; i < 4; i++)
        {
            char buf[24];
            snprintf(buf, sizeof(buf), "SLOT %d", i + 1);
            centreText(buf, 210 + i * 32, (i == cursor) ? 0xFFFFE080 : 0xFFFFFFFF);
        }
        centreText(save::available() ? "A: PLAY   B: BACK" : "NO STORAGE - B: BACK", 420, 0xFFF3DDEA);
        break;
    }

    case FLOW_MUSICROOM:
        g_MusicRoom.Draw();
        break;

    case FLOW_ENDING:
        g_Ending.Draw();
        break;

    case FLOW_STAGESELECT:
    {
        drawBackdrop(backdropTex);
        drawTextPanel(80, 100, 560, 460);
        centreText("SELECT STAGE", 120, 0xFFFFFFFF);
        for (int i = 0; i < 6; i++)
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "STAGE %d", i + 1);
            centreText(buf, 190 + i * 30, (i == cursor) ? 0xFFFFE080 : 0xFFFFFFFF);
        }
        centreText("A: DECIDE   B: BACK", 420, 0xFFF3DDEA);
        break;
    }

    case FLOW_CHARSELECT:
        drawBackdrop(backdropTex);
        drawTextPanel(80, 100, 560, 460);
        centreText("SELECT YOUR CHARACTER", 120, 0xFFFFFFFF);
        for (int i = 0; i < 4; i++)
        {
            bool sel = (i == cursor);
            centreText(kCharacterNames[i], 200 + i * 30, sel ? 0xFFFFE080 : 0xFFFFFFFF);
        }
        centreText("A: DECIDE   B: BACK", 420, 0xFFF3DDEA);
        break;

    case FLOW_DIFFICULTY:
        drawBackdrop(backdropTex);
        drawTextPanel(80, 100, 560, 460);
        centreText("SELECT DIFFICULTY", 120, 0xFFFFFFFF);
        for (int i = 0; i < 4; i++)
        {
            bool sel = (i == cursor);
            centreText(kDifficultyNames[i], 210 + i * 34, sel ? 0xFFFFE080 : 0xFFFFFFFF);
        }
        centreText("A: DECIDE   B: BACK", 420, 0xFFF3DDEA);
        break;

    case FLOW_STAGE_CLEAR:
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "STAGE %d CLEAR", (int)g_GameState.currentStage);
        centreText(buf, 200, 0xFFFFFFFF);
        snprintf(buf, sizeof(buf), "SCORE %d", (int)g_GameState.score);
        centreText(buf, 240, 0xFFFFE080);
        break;
    }

    case FLOW_GAME_OVER:
    case FLOW_ALL_CLEAR:
    {
        drawBackdrop(backdropTex);
        drawTextPanel(80, 80, 560, 460);
        bool cleared = (state == FLOW_ALL_CLEAR);
        centreText(cleared ? "ALL CLEAR" : "GAME OVER", 100, cleared ? 0xFFFFE080 : 0xFFFF8080);

        // Result table, the numbers EoSD's own result screen reports.
        static const char *const kDiffs[5] = {"EASY", "NORMAL", "HARD", "LUNATIC", "EXTRA"};
        struct Row
        {
            const char *label;
            int value;
        };
        char buf[40];
        int y = 170;
        snprintf(buf, sizeof(buf), "%-10s %s", kScoreNames[GameState::CharacterShotType() & 3],
                 kDiffs[(int)g_GameState.difficulty % 5]);
        centreText(buf, y, 0xFFC0C0FF);
        y += 34;

        const Row rows[] = {
            {"SCORE", (int)g_GameState.score},
            {"MAX POINT", (int)g_GameState.pointItemsCollected},
            {"GRAZE", (int)g_GameState.grazeInTotal},
            {"SPELL CARD", (int)g_GameState.spellcardsCaptured},
            {"MISS", (int)g_GameState.deaths},
            {"BOMB", (int)g_GameState.bombsUsed},
        };
        for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
        {
            snprintf(buf, sizeof(buf), "%-11s %9d", rows[i].label, rows[i].value);
            centreText(buf, y, 0xFFFFFFFF);
            y += 26;
        }
        if (timer > 60 && (timer / 24) & 1)
        {
            centreText("PRESS A", 430, 0xFFC0C0C0);
        }
        break;
    }

    default:
        break;
    }

    if (fadeAlpha > 0)
    {
        u32 c = ((u32)fadeAlpha << 24) | (fadeColor & 0x00FFFFFF);
        gfx::drawRect(fx(0), fx(0), fx(GAME_W), fx(GAME_H), FLOW_Z + fx(1), c, gfx::BLEND_NORMAL);
    }
}
