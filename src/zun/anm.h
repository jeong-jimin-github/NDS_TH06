// EoSD's ANM subsystem: sprite table, animation-script VM and sprite drawing.
//
// Ported from the th06 decompilation (AnmManager.cpp / AnmVm.hpp) with three
// changes forced by the DS:
//   * all float maths is 20.12 fixed point (see fx.h)
//   * AnmVm drops the cached 4x4 matrix and the sub-frame timer fields, taking
//     it from 272 to 184 bytes -- it is embedded in every bullet, item and enemy
//   * AnmLoadedSprite shrinks from 56 to 16 bytes by storing texel rectangles
//     instead of precomputed float UVs
#pragma once

#include "fx.h"
#include "platform/gfx.h"

#define ANM_MAX_SPRITES 2048
#define ANM_MAX_SCRIPTS 2048
#define ANM_MAX_FILES 48

// ---------------------------------------------------------------- opcodes ----
enum AnmOpcode
{
    AnmOpcode_Exit = 0,
    AnmOpcode_SetActiveSprite = 1,
    AnmOpcode_SetScale = 2,
    AnmOpcode_SetAlpha = 3,
    AnmOpcode_SetColor = 4,
    AnmOpcode_Jump = 5,
    AnmOpcode_Nop = 6,
    AnmOpcode_FlipX = 7,
    AnmOpcode_FlipY = 8,
    AnmOpcode_SetRotation = 9,
    AnmOpcode_SetAngleVel = 10,
    AnmOpcode_SetScaleSpeed = 11,
    AnmOpcode_Fade = 12,
    AnmOpcode_SetBlendAdditive = 13,
    AnmOpcode_SetBlendDefault = 14,
    AnmOpcode_ExitHide = 15,
    AnmOpcode_SetRandomSprite = 16,
    AnmOpcode_SetPosition = 17,
    AnmOpcode_PosTimeLinear = 18,
    AnmOpcode_PosTimeDecel = 19,
    AnmOpcode_PosTimeAccel = 20,
    AnmOpcode_Stop = 21,
    AnmOpcode_InterruptLabel = 22,
    AnmOpcode_AnchorTopLeft = 23,
    AnmOpcode_StopHide = 24,
    AnmOpcode_UsePosOffset = 25,
    AnmOpcode_SetAutoRotate = 26,
    AnmOpcode_UVScrollX = 27,
    AnmOpcode_UVScrollY = 28,
    AnmOpcode_SetVisibility = 29,
    AnmOpcode_ScaleTime = 30,
    AnmOpcode_SetZWriteDisable = 31,
};

enum AnmVmFlagBits
{
    AnmVmFlag_Visible = 1 << 0,
    AnmVmFlag_Flag1 = 1 << 1,
    AnmVmFlag_BlendAdditive = 1 << 2,
    AnmVmFlag_ColorOpAdd = 1 << 3,
    AnmVmFlag_Flag4 = 1 << 4,
    AnmVmFlag_UsePosOffset = 1 << 5,
    AnmVmFlag_FlipX = 1 << 6,
    AnmVmFlag_FlipY = 1 << 7,
    AnmVmFlag_AnchorLeft = 1 << 8,
    AnmVmFlag_AnchorTop = 1 << 9,
    AnmVmFlag_PosTimeShift = 10, // 2 bits: 0 linear, 1 decel, 2 accel
    AnmVmFlag_PosTimeMask = 3 << 10,
    AnmVmFlag_ZWriteDisable = 1 << 12,
    AnmVmFlag_IsStopped = 1 << 13,
};

// ---------------------------------------------------------------- records ----
struct AnmInstr
{
    i16 time;
    u8 opcode;
    u8 argBytes;
    u32 args[];
};

static inline const AnmInstr *anmNext(const AnmInstr *i)
{
    return (const AnmInstr *)((const u8 *)i->args + i->argBytes);
}

struct AnmSprite
{
    u16 u, v;     // texel offset inside the band texture
    u16 tw, th;   // texel extent
    i16 srcW;     // logical size in 640x480 game pixels
    i16 srcH;
    i16 tex;      // gfx texture slot, -1 when the sprite is not loaded
    u16 pad;
};

struct ZunTimer
{
    i32 current;
    i32 previous;

    void Initialize()
    {
        current = 0;
        previous = -999;
    }
    void InitializeForPopup()
    {
        current = 0;
        previous = -999;
    }
    void SetCurrent(i32 v)
    {
        current = v;
        previous = -999;
    }
    void Tick()
    {
        previous = current;
        current++;
    }
    void Increment(i32 v)
    {
        current += v;
    }
    void Decrement(i32 v)
    {
        current -= v;
    }
    i32 AsFrames() const
    {
        return current;
    }
    bool HasTicked() const
    {
        return current != previous;
    }
};

struct AnmVm
{
    fxVec3 rotation;
    fxVec3 angleVel;
    fxVec3 pos;
    fxVec3 posOffset;
    fxVec3 posInterpInitial;
    fxVec3 posInterpFinal;
    fx scaleX, scaleY;
    fx scaleInterpFinalX, scaleInterpFinalY;
    fx scaleInterpInitialX, scaleInterpInitialY;
    fxVec2 uvScrollPos;

    u32 color;
    u32 alphaInterpInitial;
    u32 alphaInterpFinal;

    const AnmInstr *beginingOfScript;
    const AnmInstr *currentInstruction;
    const AnmSprite *sprite;

    ZunTimer currentTimeInScript;
    i16 scaleInterpElapsed;
    i16 posInterpElapsed;
    i16 alphaInterpElapsed;

    i32 timeOfLastSpriteSet;

    u16 flags;
    i16 alphaInterpEndTime;
    i16 scaleInterpEndTime;
    i16 autoRotate;
    i16 pendingInterrupt;
    i16 posInterpEndTime;
    i16 activeSpriteIndex;
    i16 baseSpriteIndex;
    i16 anmFileIndex;
    u8 fontWidth;
    u8 fontHeight;

    void Initialize();
    void SetInvisible()
    {
        flags &= ~AnmVmFlag_Visible;
    }
    bool IsVisible() const
    {
        return (flags & AnmVmFlag_Visible) != 0;
    }
};

// ------------------------------------------------------------- the manager ---
struct AnmFileRecord
{
    void *blob;
    i16 texBase;
    i16 texCount;
    i16 spriteIdxOffset;
    i16 used;
};

struct AnmManager
{
    AnmSprite sprites[ANM_MAX_SPRITES];
    const AnmInstr *scripts[ANM_MAX_SCRIPTS];
    i16 scriptSpriteBase[ANM_MAX_SCRIPTS];
    AnmFileRecord files[ANM_MAX_FILES];
    i32 loadedSpriteCount;

    void Initialize();

    // `name` is the .nan stem, e.g. "front"; sprite/script ids are shifted by
    // spriteIdxOffset exactly as the original AnmManager::LoadAnm does.
    bool LoadAnm(int fileSlot, const char *name, int spriteIdxOffset);
    void ReleaseAnm(int fileSlot);
    void ReleaseAll();

    bool SetActiveSprite(AnmVm *vm, u32 spriteIdx);
    void SetAndExecuteScript(AnmVm *vm, const AnmInstr *script);
    void SetAndExecuteScriptIdx(AnmVm *vm, int scriptIdx)
    {
        vm->anmFileIndex = (i16)scriptIdx;
        SetAndExecuteScript(vm, scripts[scriptIdx]);
    }
    void ExecuteAnmIdx(AnmVm *vm, int scriptIdx);

    // Returns true once the script has finished.
    bool ExecuteScript(AnmVm *vm);

    void Draw(const AnmVm *vm);
    void DrawNoRotation(const AnmVm *vm);
    void DrawFacingCamera(const AnmVm *vm);
};

extern AnmManager g_AnmManager;

// EoSD's LCG, used by SetRandomSprite and by gameplay code (Rng.cpp).
struct ZunRng
{
    u32 seed;
    void Initialize(u32 s)
    {
        seed = s;
    }
    u16 GetRandomU16();
    u16 GetRandomU16InRange(u16 range);
    fx GetRandomF32InRange(fx range);
};
extern ZunRng g_Rng;
