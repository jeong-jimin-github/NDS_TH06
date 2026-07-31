// The dialogue system: EoSD's MSG scripts, portraits and text box.
//
// A stage's msg?.dat holds one script per conversation.  The stage ECL timeline
// starts one with opcode 8 and blocks on opcode 9 until it finishes, which is
// how the pre-boss and post-boss talks gate the stage.
#pragma once

#include "anm.h"
#include "fx.h"

#define MSG_LINES 2
#define MSG_LINE_CHARS 48

#pragma pack(push, 1)
struct MsgRawHeader
{
    i32 numScripts;
    u32 scriptOffsets[1];
};

struct MsgRawInstr
{
    u16 time;
    u8 opcode;
    u8 argSize;
    u8 args[];
};
#pragma pack(pop)

static inline const MsgRawInstr *msgNext(const MsgRawInstr *i)
{
    return (const MsgRawInstr *)((const u8 *)i + 4 + i->argSize);
}

enum MsgOpcode
{
    MSG_DELETE = 0,
    MSG_PORTRAIT_SCRIPT,
    MSG_PORTRAIT_SPRITE,
    MSG_TEXT,
    MSG_WAIT,
    MSG_ANM_INTERRUPT,
    MSG_ECL_RESUME,
    MSG_MUSIC,
    MSG_TEXT_INTRO,
    MSG_STAGE_RESULTS,
    MSG_HALT,
    MSG_STAGE_END,
    MSG_MUSIC_FADEOUT,
    MSG_WAIT_SKIPPABLE,
};

struct MsgVm
{
    void *blob;
    const MsgRawHeader *header;
    const MsgRawInstr *current;
    i32 currentScript;   // -1 when idle
    i32 time;
    i32 waitUntil;
    bool halted;         // waiting for the player to press shoot
    bool skippable;
    bool stageEnd;

    AnmVm portraits[2];
    bool portraitVisible[2];

    char lines[MSG_LINES][MSG_LINE_CHARS];
    u32 lineColors[MSG_LINES];
    char intro[MSG_LINES][MSG_LINE_CHARS];
    i32 introTimer;

    bool LoadStage(int stage);
    void Unload(void);
    void Reset(void);

    void Start(int scriptIdx);
    void Update(void);
    void Draw(void);

    bool Active(void) const
    {
        return currentScript >= 0;
    }
    bool WantsStageEnd(void) const
    {
        return stageEnd;
    }
};

extern MsgVm g_Msg;
