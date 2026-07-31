#include "msgvm.h"

#include "anmidx.h"
#include "gamestate.h"
#include "msgfont.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

MsgVm g_Msg;

// Portrait and text-box placement in 640x480 game space, following the original:
// the speaking portraits flank the playfield and the text sits along the bottom.
#define MSG_TEXT_X fx(64)
#define MSG_TEXT_Y0 fx(368)
#define MSG_TEXT_SIZE fx(26)
#define MSG_Z fx(0.9f)
#define MSG_PORTRAIT_Z fx(0.85f)

// Which face sheets each stage's boss uses, from Gui::ActualAddedCallback.
struct StageFaces
{
    const char *a;
    const char *b;
    const char *c;
};
static const StageFaces kStageFaces[8] = {
    {NULL, NULL, NULL},                    // unused
    {"face03a", "face03b", NULL},          // stage 1: Rumia
    {"face05a", NULL, NULL},               // stage 2: Cirno
    {"face06a", "face06b", NULL},          // stage 3: Meiling
    {"face08a", "face08b", NULL},          // stage 4: Patchouli
    {"face09a", "face09b", NULL},          // stage 5: Sakuya
    {"face09b", "face10a", "face10b"},     // stage 6: Remilia
    {"face08a", "face12a", "face12b"},     // extra: Flandre
};

bool MsgVm::LoadStage(int stage)
{
    Unload();

    // Player portraits.
    const char *pa = (g_GameState.character == 0) ? "face00a" : "face01a";
    const char *pb = (g_GameState.character == 0) ? "face00b" : "face01b";
    const char *pc = (g_GameState.character == 0) ? "face00c" : "face01c";
    g_AnmManager.LoadAnm(ANM_FILE_FACE_CHARA_A, pa, ANM_OFFSET_FACE_CHARA_A);
    g_AnmManager.LoadAnm(ANM_FILE_FACE_CHARA_B, pb, ANM_OFFSET_FACE_CHARA_B);
    g_AnmManager.LoadAnm(ANM_FILE_FACE_CHARA_C, pc, ANM_OFFSET_FACE_CHARA_C);

    if (stage >= 1 && stage <= 7)
    {
        const StageFaces *sf = &kStageFaces[stage];
        if (sf->a)
        {
            g_AnmManager.LoadAnm(ANM_FILE_FACE_STAGE_A, sf->a, ANM_OFFSET_FACE_STAGE_A);
        }
        if (sf->b)
        {
            g_AnmManager.LoadAnm(ANM_FILE_FACE_STAGE_B, sf->b, ANM_OFFSET_FACE_STAGE_B);
        }
        if (sf->c)
        {
            g_AnmManager.LoadAnm(ANM_FILE_FACE_STAGE_C, sf->c, ANM_OFFSET_FACE_STAGE_C);
        }
    }

    char path[48];
    snprintf(path, sizeof(path), "nitro:/msg/msg%d.dat", stage);
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    blob = malloc(size);
    if (!blob || fread(blob, 1, size, f) != (size_t)size)
    {
        free(blob);
        blob = NULL;
        fclose(f);
        return false;
    }
    fclose(f);
    header = (const MsgRawHeader *)blob;
    Reset();
    return true;
}

void MsgVm::Unload(void)
{
    if (blob)
    {
        free(blob);
        blob = NULL;
    }
    header = NULL;
    Reset();
}

void MsgVm::Reset(void)
{
    current = NULL;
    currentScript = -1;
    time = 0;
    waitUntil = 0;
    halted = false;
    skippable = false;
    stageEnd = false;
    introTimer = 0;
    memset(lines, 0, sizeof(lines));
    memset(intro, 0, sizeof(intro));
    portraitVisible[0] = portraitVisible[1] = false;
    for (int i = 0; i < MSG_LINES; i++)
    {
        lineColors[i] = 0xFFFFFFFF;
    }
}

void MsgVm::Start(int scriptIdx)
{
    if (!header || scriptIdx < 0 || scriptIdx >= header->numScripts)
    {
        return;
    }
    current = (const MsgRawInstr *)((const u8 *)blob + header->scriptOffsets[scriptIdx]);
    currentScript = scriptIdx;
    time = 0;
    waitUntil = 0;
    halted = false;
    stageEnd = false;
    memset(lines, 0, sizeof(lines));
}

void MsgVm::Update(void)
{
    if (introTimer > 0)
    {
        introTimer--;
    }
    if (!Active() || !current)
    {
        return;
    }

    // A halt waits for the shoot button; a skippable wait can be cut short.
    if (halted)
    {
        if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
        {
            halted = false;
            snd::queue(SFX_MENU_OK);
        }
        else
        {
            return;
        }
    }
    if (time < waitUntil)
    {
        if (skippable && IS_PRESSED(TH_BUTTON_SKIP))
        {
            waitUntil = time;
        }
        else
        {
            time++;
            for (int i = 0; i < 2; i++)
            {
                g_AnmManager.ExecuteScript(&portraits[i]);
            }
            return;
        }
    }

    int guard = 0;
    while (current && current->time <= time && ++guard < 256)
    {
        const u8 *a = current->args;
        switch (current->opcode)
        {
        case MSG_DELETE:
            // Opcode 0 *ends* the conversation (GuiImpl::RunMsg sets
            // currentMsgIdx = -1 and bails).  The scripts in one msg?.dat are
            // packed back to back, so treating it as "just clear the text box"
            // ran the pre-boss conversation straight on into the post-boss one --
            // which closes with STAGERESULTS/MUSICFADEOUT/STAGEEND, tearing the
            // stage down a couple of seconds after the first dialogue.
            memset(lines, 0, sizeof(lines));
            current = NULL;
            currentScript = -1;
            portraitVisible[0] = portraitVisible[1] = false;
            return;

        case MSG_PORTRAIT_SCRIPT:
        {
            i16 who = (i16)(a[0] | (a[1] << 8));
            i16 script = (i16)(a[2] | (a[3] << 8));
            int slot = (who & 1);
            int base = slot == 0 ? ANM_OFFSET_FACE_CHARA_A : ANM_OFFSET_FACE_STAGE_A;
            g_AnmManager.SetAndExecuteScriptIdx(&portraits[slot], base + script);
            portraitVisible[slot] = true;
            break;
        }

        case MSG_PORTRAIT_SPRITE:
        {
            i16 who = (i16)(a[0] | (a[1] << 8));
            i16 sprite = (i16)(a[2] | (a[3] << 8));
            int slot = (who & 1);
            int base = slot == 0 ? ANM_OFFSET_FACE_CHARA_A : ANM_OFFSET_FACE_STAGE_A;
            portraits[slot].Initialize();
            if (g_AnmManager.SetActiveSprite(&portraits[slot], base + sprite))
            {
                portraitVisible[slot] = true;
            }
            break;
        }

        case MSG_TEXT:
        {
            i16 colour = (i16)(a[0] | (a[1] << 8));
            i16 line = (i16)(a[2] | (a[3] << 8));
            if (line >= 0 && line < MSG_LINES)
            {
                size_t n = current->argSize > 4 ? current->argSize - 4 : 0;
                if (n >= MSG_LINE_CHARS)
                {
                    n = MSG_LINE_CHARS - 1;
                }
                memcpy(lines[line], a + 4, n);
                lines[line][n] = '\0';
                // Colour 0 is the player's line, 1 the enemy's.
                lineColors[line] = (colour == 0) ? 0xFFFFFFFF : 0xFFFFC0C0;
            }
            break;
        }

        case MSG_TEXT_INTRO:
        {
            i16 line = (i16)(a[2] | (a[3] << 8));
            if (line >= 0 && line < MSG_LINES)
            {
                size_t n = current->argSize > 4 ? current->argSize - 4 : 0;
                if (n >= MSG_LINE_CHARS)
                {
                    n = MSG_LINE_CHARS - 1;
                }
                memcpy(intro[line], a + 4, n);
                intro[line][n] = '\0';
                introTimer = 240;
            }
            break;
        }

        case MSG_WAIT:
        case MSG_WAIT_SKIPPABLE:
        {
            i32 frames = (i32)(a[0] | (a[1] << 8) | (a[2] << 16) | ((u32)a[3] << 24));
            waitUntil = time + frames;
            skippable = (current->opcode == MSG_WAIT_SKIPPABLE);
            current = msgNext(current);
            return;
        }

        case MSG_ANM_INTERRUPT:
        {
            i16 who = (i16)(a[0] | (a[1] << 8));
            int slot = (who & 1);
            portraits[slot].pendingInterrupt = (i16)(current->argSize > 2 ? a[2] : 0);
            break;
        }

        case MSG_MUSIC:
        {
            i32 track = (i32)(a[0] | (a[1] << 8));
            if (track > 0)
            {
                snd::playBgm(track, true);
            }
            break;
        }

        case MSG_MUSIC_FADEOUT:
            snd::stopBgm();
            break;

        case MSG_HALT:
            halted = true;
            current = msgNext(current);
            return;

        case MSG_STAGE_END:
            stageEnd = true;
            current = NULL;
            currentScript = -1;
            return;

        case MSG_ECL_RESUME:
        case MSG_STAGE_RESULTS:
        default:
            break;
        }
        current = msgNext(current);
    }

    if (!current)
    {
        currentScript = -1;
    }
    time++;
    for (int i = 0; i < 2; i++)
    {
        g_AnmManager.ExecuteScript(&portraits[i]);
    }
}

void MsgVm::Draw(void)
{
    // Stage title card.
    if (introTimer > 0)
    {
        u32 alpha = introTimer > 60 ? 255u : (u32)(introTimer * 255 / 60);
        for (int i = 0; i < MSG_LINES; i++)
        {
            if (intro[i][0])
            {
                int w = msgfont::measure(intro[i], MSG_TEXT_SIZE);
                msgfont::draw(intro[i], fx(GAME_REGION_LEFT + GAME_REGION_WIDTH / 2 - w / 2), fx(120 + i * 34),
                              MSG_Z, MSG_TEXT_SIZE, (alpha << 24) | 0xFFFFC0);
            }
        }
    }

    if (!Active() && !lines[0][0] && !lines[1][0])
    {
        return;
    }

    // Portraits: the player on the left, the enemy on the right.
    static const fx kPortraitX[2] = {fx(GAME_REGION_LEFT + 80), fx(GAME_REGION_LEFT + GAME_REGION_WIDTH - 80)};
    for (int i = 0; i < 2; i++)
    {
        if (!portraitVisible[i] || !portraits[i].sprite)
        {
            continue;
        }
        portraits[i].pos.x = kPortraitX[i];
        portraits[i].pos.y = fx(GAME_REGION_TOP + GAME_REGION_HEIGHT - 150);
        portraits[i].pos.z = MSG_PORTRAIT_Z;
        // The faces are drawn at half scale: they are 256 px tall originals in a
        // 448 px playfield.
        portraits[i].scaleX = fx(0.75f);
        portraits[i].scaleY = fx(0.75f);
        g_AnmManager.Draw(&portraits[i]);
    }

    // Text box background, then the two dialogue lines.
    if (lines[0][0] || lines[1][0])
    {
        gfx::drawRect(fx(GAME_REGION_LEFT + 8), fx(356), fx(GAME_REGION_LEFT + GAME_REGION_WIDTH - 8), fx(440),
                      MSG_Z - fx(0.05f), 0xA0000000, gfx::BLEND_NORMAL);
        for (int i = 0; i < MSG_LINES; i++)
        {
            if (lines[i][0])
            {
                msgfont::draw(lines[i], MSG_TEXT_X, MSG_TEXT_Y0 + fx(i * 32), MSG_Z, MSG_TEXT_SIZE, lineColors[i]);
            }
        }
    }
}
