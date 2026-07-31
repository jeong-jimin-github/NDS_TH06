#include "anm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AnmManager g_AnmManager;
ZunRng g_Rng;

// ------------------------------------------------------------------- rng -----
static inline u16 rotl16(u16 n, u8 s)
{
    return (u16)((n << s) | (n >> (16 - s)));
}

u16 ZunRng::GetRandomU16()
{
    u16 a = (u16)((seed ^ 0x9630) - 0x6553);
    seed = rotl16(a, 2);
    return (u16)seed;
}

u16 ZunRng::GetRandomU16InRange(u16 range)
{
    return range != 0 ? (u16)(GetRandomU16() % range) : 0;
}

fx ZunRng::GetRandomF32InRange(fx range)
{
    // The original divides a random u32 by 0xFFFFFFFF to get [0,1); taking the
    // top 12 bits gives the same distribution at 20.12's resolution.
    u32 r = ((u32)GetRandomU16() << 16) | GetRandomU16();
    return fx::raw(r >> 20) * range;
}

// ------------------------------------------------------------------ colour ---
#define COLOR_A(c) ((c) >> 24)
#define COLOR_R(c) (((c) >> 16) & 0xFF)
#define COLOR_G(c) (((c) >> 8) & 0xFF)
#define COLOR_B(c) ((c) & 0xFF)
#define COLOR_MAKE(a, r, g, b) (((u32)(a) << 24) | ((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))
#define COLOR_WHITE 0xFFFFFFFFu

static inline u32 colorComponent(u32 c, int idx)
{
    return (c >> (idx * 8)) & 0xFF;
}
static inline void colorSetComponent(u32 *c, int idx, u32 v)
{
    *c = (*c & ~(0xFFu << (idx * 8))) | ((v & 0xFF) << (idx * 8));
}

// ------------------------------------------------------------------- AnmVm ---
void AnmVm::Initialize()
{
    uvScrollPos = fxVec2();
    scaleInterpFinalX = fx();
    scaleInterpFinalY = fx();
    angleVel = fxVec3();
    rotation = fxVec3();
    scaleX = fx(1);
    scaleY = fx(1);
    scaleInterpEndTime = 0;
    alphaInterpEndTime = 0;
    color = COLOR_WHITE;
    flags = AnmVmFlag_Visible | AnmVmFlag_Flag1;
    autoRotate = 0;
    pendingInterrupt = 0;
    posInterpEndTime = 0;
    currentTimeInScript.Initialize();
}

// --------------------------------------------------------------- .nan load ---
namespace
{

#pragma pack(push, 1)
struct NanHeader
{
    char magic[4];
    u16 numSprites;
    u16 numScripts;
    u8 numBands;
    u8 scaleDiv;
    u16 flags;
    u32 spriteOff;
    u32 scriptOff;
    u32 codeOff;
    u32 nameOff;
    u32 fileSize;
};

struct NanSprite
{
    u16 id;
    u8 band;
    u8 pad;
    u16 u, v, w, h;
    u16 srcW, srcH;
};

struct NanScript
{
    u16 id;
    u16 pad;
    u32 codeOffset;
};
#pragma pack(pop)

void *readWholeFile(const char *path, long *outSize)
{
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc(size);
    if (!buf)
    {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, size, f) != (size_t)size)
    {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    if (outSize)
    {
        *outSize = size;
    }
    return buf;
}

} // namespace

void AnmManager::Initialize()
{
    for (int i = 0; i < ANM_MAX_SPRITES; i++)
    {
        sprites[i].tex = -1;
    }
    memset(scripts, 0, sizeof(scripts));
    memset(scriptSpriteBase, 0, sizeof(scriptSpriteBase));
    memset(files, 0, sizeof(files));
    loadedSpriteCount = 0;
}

bool AnmManager::LoadAnm(int fileSlot, const char *name, int spriteIdxOffset)
{
    ReleaseAnm(fileSlot);

    char path[80];
    snprintf(path, sizeof(path), "nitro:/anm/%s.nan", name);
    long size = 0;
    void *blob = readWholeFile(path, &size);
    if (!blob)
    {
        return false;
    }

    const NanHeader *hdr = (const NanHeader *)blob;
    if (memcmp(hdr->magic, "NAN1", 4) != 0)
    {
        free(blob);
        return false;
    }

    int texBase = 0, texCount = 0;
    const char *texStem = (const char *)blob + hdr->nameOff;
    if (hdr->numBands > 0 && texStem[0])
    {
        char tpath[80];
        snprintf(tpath, sizeof(tpath), "nitro:/tex/%s.ntx", texStem);
        texBase = gfx::loadNtx(tpath, &texCount);
        if (texBase < 0)
        {
            free(blob);
            return false;
        }
    }

    const NanSprite *sp = (const NanSprite *)((const u8 *)blob + hdr->spriteOff);
    for (int i = 0; i < hdr->numSprites; i++)
    {
        int idx = sp[i].id + spriteIdxOffset;
        if (idx < 0 || idx >= ANM_MAX_SPRITES)
        {
            continue;
        }
        AnmSprite *d = &sprites[idx];
        d->u = sp[i].u;
        d->v = sp[i].v;
        d->tw = sp[i].w;
        d->th = sp[i].h;
        d->srcW = (i16)sp[i].srcW;
        d->srcH = (i16)sp[i].srcH;
        d->tex = (sp[i].band == 0xFF || texCount == 0) ? -1 : (i16)(texBase + sp[i].band);
        loadedSpriteCount++;
    }

    const NanScript *sc = (const NanScript *)((const u8 *)blob + hdr->scriptOff);
    const u8 *code = (const u8 *)blob + hdr->codeOff;
    for (int i = 0; i < hdr->numScripts; i++)
    {
        int idx = sc[i].id + spriteIdxOffset;
        if (idx < 0 || idx >= ANM_MAX_SCRIPTS)
        {
            continue;
        }
        scripts[idx] = (const AnmInstr *)(code + sc[i].codeOffset);
        scriptSpriteBase[idx] = (i16)spriteIdxOffset;
    }

    files[fileSlot].blob = blob;
    files[fileSlot].texBase = (i16)texBase;
    files[fileSlot].texCount = (i16)texCount;
    files[fileSlot].spriteIdxOffset = (i16)spriteIdxOffset;
    files[fileSlot].used = 1;
    return true;
}

void AnmManager::ReleaseAnm(int fileSlot)
{
    AnmFileRecord *r = &files[fileSlot];
    if (!r->used)
    {
        return;
    }

    const NanHeader *hdr = (const NanHeader *)r->blob;
    const NanSprite *sp = (const NanSprite *)((const u8 *)r->blob + hdr->spriteOff);
    for (int i = 0; i < hdr->numSprites; i++)
    {
        int idx = sp[i].id + r->spriteIdxOffset;
        if (idx >= 0 && idx < ANM_MAX_SPRITES)
        {
            memset(&sprites[idx], 0, sizeof(sprites[idx]));
            sprites[idx].tex = -1;
        }
    }
    const NanScript *sc = (const NanScript *)((const u8 *)r->blob + hdr->scriptOff);
    for (int i = 0; i < hdr->numScripts; i++)
    {
        int idx = sc[i].id + r->spriteIdxOffset;
        if (idx >= 0 && idx < ANM_MAX_SCRIPTS)
        {
            scripts[idx] = NULL;
            scriptSpriteBase[idx] = 0;
        }
    }
    if (r->texCount > 0)
    {
        gfx::freeNtxRange(r->texBase, r->texCount);
    }
    free(r->blob);
    memset(r, 0, sizeof(*r));
}

void AnmManager::ReleaseAll()
{
    for (int i = 0; i < ANM_MAX_FILES; i++)
    {
        ReleaseAnm(i);
    }
    Initialize();
}

bool AnmManager::SetActiveSprite(AnmVm *vm, u32 spriteIdx)
{
    if (spriteIdx >= ANM_MAX_SPRITES || sprites[spriteIdx].tex < 0)
    {
        return false;
    }
    vm->activeSpriteIndex = (i16)spriteIdx;
    vm->sprite = &sprites[spriteIdx];
    return true;
}

void AnmManager::SetAndExecuteScript(AnmVm *vm, const AnmInstr *script)
{
    vm->flags &= ~(AnmVmFlag_FlipX | AnmVmFlag_FlipY);
    vm->Initialize();
    vm->beginingOfScript = script;
    vm->currentInstruction = script;
    vm->currentTimeInScript.current = 0;
    vm->currentTimeInScript.previous = -999;
    vm->flags &= ~AnmVmFlag_Visible;
    if (script)
    {
        ExecuteScript(vm);
    }
}

void AnmManager::ExecuteAnmIdx(AnmVm *vm, int scriptIdx)
{
    vm->anmFileIndex = (i16)scriptIdx;
    vm->pos = fxVec3();
    vm->posOffset = fxVec3();
    vm->fontHeight = 15;
    vm->fontWidth = 15;
    SetAndExecuteScript(vm, scripts[scriptIdx]);
}

// ------------------------------------------------------------------ the VM ---
#define ArgI32(n) ((i32)cur->args[n])
#define ArgU32(n) (cur->args[n])
#define ArgFx(n) (fx::raw((i32)cur->args[n]))

bool AnmManager::ExecuteScript(AnmVm *vm)
{
    const AnmInstr *cur;
    const AnmInstr *fallback;

    if (vm->currentInstruction == NULL)
    {
        return true;
    }
    if (vm->pendingInterrupt != 0)
    {
        goto handleInterrupt;
    }

    while (cur = vm->currentInstruction, cur->time <= vm->currentTimeInScript.AsFrames())
    {
        switch (cur->opcode)
        {
        case AnmOpcode_Exit:
            vm->flags &= ~AnmVmFlag_Visible;
            // fall through
        case AnmOpcode_ExitHide:
            vm->currentInstruction = NULL;
            return true;

        case AnmOpcode_SetActiveSprite:
            vm->flags |= AnmVmFlag_Visible;
            SetActiveSprite(vm, ArgI32(0) + scriptSpriteBase[vm->anmFileIndex]);
            vm->timeOfLastSpriteSet = vm->currentTimeInScript.AsFrames();
            break;

        case AnmOpcode_SetRandomSprite:
            vm->flags |= AnmVmFlag_Visible;
            SetActiveSprite(vm, ArgI32(0) + g_Rng.GetRandomU16InRange((u16)ArgI32(1)) +
                                    scriptSpriteBase[vm->anmFileIndex]);
            vm->timeOfLastSpriteSet = vm->currentTimeInScript.AsFrames();
            break;

        case AnmOpcode_SetScale:
            vm->scaleX = ArgFx(0);
            vm->scaleY = ArgFx(1);
            break;

        case AnmOpcode_SetAlpha:
            colorSetComponent(&vm->color, 3, ArgI32(0) & 0xFF);
            break;

        case AnmOpcode_SetColor:
            vm->color = (ArgU32(0) & 0x00FFFFFF) | (vm->color & 0xFF000000);
            break;

        case AnmOpcode_Jump:
            vm->currentInstruction = (const AnmInstr *)((const u8 *)vm->beginingOfScript + ArgI32(0));
            vm->currentTimeInScript.current = vm->currentInstruction->time;
            continue;

        case AnmOpcode_FlipX:
            vm->flags ^= AnmVmFlag_FlipX;
            vm->scaleX = -vm->scaleX;
            break;

        case AnmOpcode_FlipY:
            vm->flags ^= AnmVmFlag_FlipY;
            vm->scaleY = -vm->scaleY;
            break;

        case AnmOpcode_UsePosOffset:
            if (ArgI32(0))
            {
                vm->flags |= AnmVmFlag_UsePosOffset;
            }
            else
            {
                vm->flags &= ~AnmVmFlag_UsePosOffset;
            }
            break;

        case AnmOpcode_SetRotation:
            vm->rotation = fxVec3(ArgFx(0), ArgFx(1), ArgFx(2));
            break;

        case AnmOpcode_SetAngleVel:
            vm->angleVel = fxVec3(ArgFx(0), ArgFx(1), ArgFx(2));
            break;

        case AnmOpcode_SetScaleSpeed:
            vm->scaleInterpFinalX = ArgFx(0);
            vm->scaleInterpFinalY = ArgFx(1);
            vm->scaleInterpEndTime = 0;
            break;

        case AnmOpcode_ScaleTime:
            vm->scaleInterpFinalX = ArgFx(0);
            vm->scaleInterpFinalY = ArgFx(1);
            vm->scaleInterpEndTime = (i16)ArgI32(2);
            vm->scaleInterpElapsed = 0;
            vm->scaleInterpInitialX = vm->scaleX;
            vm->scaleInterpInitialY = vm->scaleY;
            break;

        case AnmOpcode_Fade:
            vm->alphaInterpInitial = vm->color;
            vm->alphaInterpFinal = (vm->color & 0x00FFFFFF) | ((ArgU32(0) & 0xFF) << 24);
            vm->alphaInterpEndTime = (i16)ArgU32(1);
            vm->alphaInterpElapsed = 0;
            break;

        case AnmOpcode_SetBlendAdditive:
            vm->flags |= AnmVmFlag_BlendAdditive;
            break;

        case AnmOpcode_SetBlendDefault:
            vm->flags &= ~AnmVmFlag_BlendAdditive;
            break;

        case AnmOpcode_SetPosition:
            if (!(vm->flags & AnmVmFlag_UsePosOffset))
            {
                vm->pos = fxVec3(ArgFx(0), ArgFx(1), ArgFx(2));
            }
            else
            {
                vm->posOffset = fxVec3(ArgFx(0), ArgFx(1), ArgFx(2));
            }
            break;

        case AnmOpcode_PosTimeAccel:
            vm->flags = (vm->flags & ~AnmVmFlag_PosTimeMask) | (2 << AnmVmFlag_PosTimeShift);
            goto posTime;
        case AnmOpcode_PosTimeDecel:
            vm->flags = (vm->flags & ~AnmVmFlag_PosTimeMask) | (1 << AnmVmFlag_PosTimeShift);
            goto posTime;
        case AnmOpcode_PosTimeLinear:
            vm->flags = vm->flags & ~AnmVmFlag_PosTimeMask;
        posTime:
            vm->posInterpInitial = (vm->flags & AnmVmFlag_UsePosOffset) ? vm->posOffset : vm->pos;
            vm->posInterpFinal = fxVec3(ArgFx(0), ArgFx(1), ArgFx(2));
            vm->posInterpEndTime = (i16)ArgI32(3);
            vm->posInterpElapsed = 0;
            break;

        case AnmOpcode_StopHide:
            vm->flags &= ~AnmVmFlag_Visible;
            // fall through
        case AnmOpcode_Stop:
            if (vm->pendingInterrupt == 0)
            {
                vm->flags |= AnmVmFlag_IsStopped;
                vm->currentTimeInScript.Decrement(1);
                goto tickState;
            }
        handleInterrupt:
            fallback = NULL;
            cur = vm->beginingOfScript;
            while ((cur->opcode != AnmOpcode_InterruptLabel || vm->pendingInterrupt != ArgI32(0)) &&
                   cur->opcode != AnmOpcode_Exit && cur->opcode != AnmOpcode_ExitHide)
            {
                if (cur->opcode == AnmOpcode_InterruptLabel && ArgI32(0) == -1)
                {
                    fallback = cur;
                }
                cur = anmNext(cur);
            }
            vm->pendingInterrupt = 0;
            vm->flags &= ~AnmVmFlag_IsStopped;
            if (cur->opcode != AnmOpcode_InterruptLabel)
            {
                if (fallback == NULL)
                {
                    vm->currentTimeInScript.Decrement(1);
                    goto tickState;
                }
                cur = fallback;
            }
            cur = anmNext(cur);
            vm->currentInstruction = cur;
            vm->currentTimeInScript.SetCurrent(cur->time);
            vm->flags |= AnmVmFlag_Visible;
            continue;

        case AnmOpcode_SetVisibility:
            if (ArgI32(0))
            {
                vm->flags |= AnmVmFlag_Visible;
            }
            else
            {
                vm->flags &= ~AnmVmFlag_Visible;
            }
            break;

        case AnmOpcode_AnchorTopLeft:
            vm->flags |= AnmVmFlag_AnchorLeft | AnmVmFlag_AnchorTop;
            break;

        case AnmOpcode_SetAutoRotate:
            vm->autoRotate = (i16)ArgI32(0);
            break;

        case AnmOpcode_UVScrollX:
            vm->uvScrollPos.x += ArgFx(0);
            if (vm->uvScrollPos.x >= fx(1))
            {
                vm->uvScrollPos.x -= fx(1);
            }
            else if (vm->uvScrollPos.x < fx(0))
            {
                vm->uvScrollPos.x += fx(1);
            }
            break;

        case AnmOpcode_UVScrollY:
            vm->uvScrollPos.y += ArgFx(0);
            if (vm->uvScrollPos.y >= fx(1))
            {
                vm->uvScrollPos.y -= fx(1);
            }
            else if (vm->uvScrollPos.y < fx(0))
            {
                vm->uvScrollPos.y += fx(1);
            }
            break;

        case AnmOpcode_SetZWriteDisable:
            if (ArgI32(0))
            {
                vm->flags |= AnmVmFlag_ZWriteDisable;
            }
            else
            {
                vm->flags &= ~AnmVmFlag_ZWriteDisable;
            }
            break;

        case AnmOpcode_Nop:
        case AnmOpcode_InterruptLabel:
        default:
            break;
        }
        vm->currentInstruction = anmNext(cur);
    }

tickState:
    if (vm->angleVel.x.v != 0)
    {
        vm->rotation.x = fxNormalizeAngle(vm->rotation.x + vm->angleVel.x);
    }
    if (vm->angleVel.y.v != 0)
    {
        vm->rotation.y = fxNormalizeAngle(vm->rotation.y + vm->angleVel.y);
    }
    if (vm->angleVel.z.v != 0)
    {
        vm->rotation.z = fxNormalizeAngle(vm->rotation.z + vm->angleVel.z);
    }

    if (vm->scaleInterpEndTime > 0)
    {
        vm->scaleInterpElapsed++;
        if (vm->scaleInterpElapsed >= vm->scaleInterpEndTime)
        {
            vm->scaleX = vm->scaleInterpFinalX;
            vm->scaleY = vm->scaleInterpFinalY;
            vm->scaleInterpEndTime = 0;
            vm->scaleInterpFinalX = fx();
            vm->scaleInterpFinalY = fx();
        }
        else
        {
            fx t = fx(vm->scaleInterpElapsed) / fx(vm->scaleInterpEndTime);
            vm->scaleX = (vm->scaleInterpFinalX - vm->scaleInterpInitialX) * t + vm->scaleInterpInitialX;
            vm->scaleY = (vm->scaleInterpFinalY - vm->scaleInterpInitialY) * t + vm->scaleInterpInitialY;
        }
        if (vm->flags & AnmVmFlag_FlipX)
        {
            vm->scaleX = -vm->scaleX;
        }
        if (vm->flags & AnmVmFlag_FlipY)
        {
            vm->scaleY = -vm->scaleY;
        }
    }
    else
    {
        vm->scaleX += vm->scaleInterpFinalX;
        vm->scaleY += vm->scaleInterpFinalY;
    }

    if (vm->alphaInterpEndTime > 0)
    {
        vm->alphaInterpElapsed++;
        fx t = fx(vm->alphaInterpElapsed) / fx(vm->alphaInterpEndTime);
        if (t > fx(1))
        {
            t = fx(1);
        }
        u32 out = vm->alphaInterpInitial;
        for (int i = 0; i < 4; i++)
        {
            i32 from = (i32)colorComponent(vm->alphaInterpInitial, i);
            i32 to = (i32)colorComponent(vm->alphaInterpFinal, i);
            i32 val = (fx(to - from) * t).toInt() + from;
            if (val < 0)
            {
                val = 0;
            }
            colorSetComponent(&out, i, val >= 256 ? 255 : (u32)val);
        }
        vm->color = out;
        if (vm->alphaInterpElapsed >= vm->alphaInterpEndTime)
        {
            vm->alphaInterpEndTime = 0;
        }
    }

    if (vm->posInterpEndTime != 0)
    {
        fx t = fx(vm->posInterpElapsed) / fx(vm->posInterpEndTime);
        if (t > fx(1))
        {
            t = fx(1);
        }
        switch ((vm->flags & AnmVmFlag_PosTimeMask) >> AnmVmFlag_PosTimeShift)
        {
        case 1: {
            fx u = fx(1) - t;
            t = fx(1) - u * u;
            break;
        }
        case 2: {
            fx u = fx(1) - t;
            u = u * u;
            t = fx(1) - u * u;
            break;
        }
        default:
            break;
        }
        fx inv = fx(1) - t;
        fxVec3 p(vm->posInterpFinal.x * t + vm->posInterpInitial.x * inv,
                 vm->posInterpFinal.y * t + vm->posInterpInitial.y * inv,
                 vm->posInterpFinal.z * t + vm->posInterpInitial.z * inv);
        if (!(vm->flags & AnmVmFlag_UsePosOffset))
        {
            vm->pos = p;
        }
        else
        {
            vm->posOffset = p;
        }
        if (vm->posInterpElapsed >= vm->posInterpEndTime)
        {
            vm->posInterpEndTime = 0;
        }
        vm->posInterpElapsed++;
    }

    vm->currentTimeInScript.Tick();
    return false;
}

// -------------------------------------------------------------- rendering ----
namespace
{

// The DS clips per polygon, but rejecting fully off-screen sprites on the CPU is
// far cheaper than pushing them through the geometry engine.
inline bool cull(const fx *xs, const fx *ys)
{
    fx minX = fxMin(fxMin(xs[0], xs[1]), fxMin(xs[2], xs[3]));
    fx maxX = fxMax(fxMax(xs[0], xs[1]), fxMax(xs[2], xs[3]));
    fx minY = fxMin(fxMin(ys[0], ys[1]), fxMin(ys[2], ys[3]));
    fx maxY = fxMax(fxMax(ys[0], ys[1]), fxMax(ys[2], ys[3]));
    return maxX < fx(0) || maxY < fx(0) || minX > fx(GAME_W) || minY > fx(GAME_H);
}

inline void emit(const AnmVm *vm, const fx *xs, const fx *ys)
{
    const AnmSprite *sp = vm->sprite;
    if (!sp || sp->tex < 0)
    {
        return;
    }
    if (cull(xs, ys))
    {
        return;
    }

    int u = sp->u, v = sp->v;
    if (vm->uvScrollPos.x.v || vm->uvScrollPos.y.v)
    {
        const gfx::TexSlot *sl = gfx::slot(sp->tex);
        if (sl)
        {
            u += (vm->uvScrollPos.x * fx((int)sl->w)).toInt();
            v += (vm->uvScrollPos.y * fx((int)sl->h)).toInt();
        }
    }

    gfx::drawSprite(sp->tex, xs, ys, vm->pos.z, u, v, sp->tw, sp->th, vm->color,
                    (vm->flags & AnmVmFlag_BlendAdditive) ? gfx::BLEND_ADDITIVE : gfx::BLEND_NORMAL,
                    (vm->flags & AnmVmFlag_FlipX) != 0, (vm->flags & AnmVmFlag_FlipY) != 0);
}

inline bool drawable(const AnmVm *vm)
{
    return (vm->flags & AnmVmFlag_Visible) && (vm->flags & AnmVmFlag_Flag1) && vm->color != 0 && vm->sprite != NULL;
}

} // namespace

void AnmManager::DrawNoRotation(const AnmVm *vm)
{
    if (!drawable(vm))
    {
        return;
    }
    fx halfW = (fx(vm->sprite->srcW) * vm->scaleX) / fx(2);
    fx halfH = (fx(vm->sprite->srcH) * vm->scaleY) / fx(2);

    fx xs[4], ys[4];
    if (!(vm->flags & AnmVmFlag_AnchorLeft))
    {
        xs[0] = xs[2] = vm->pos.x - halfW;
        xs[1] = xs[3] = vm->pos.x + halfW;
    }
    else
    {
        xs[0] = xs[2] = vm->pos.x;
        xs[1] = xs[3] = vm->pos.x + halfW + halfW;
    }
    if (!(vm->flags & AnmVmFlag_AnchorTop))
    {
        ys[0] = ys[1] = vm->pos.y - halfH;
        ys[2] = ys[3] = vm->pos.y + halfH;
    }
    else
    {
        ys[0] = ys[1] = vm->pos.y;
        ys[2] = ys[3] = vm->pos.y + halfH + halfH;
    }
    emit(vm, xs, ys);
}

void AnmManager::Draw(const AnmVm *vm)
{
    if (vm->rotation.z.v == 0)
    {
        DrawNoRotation(vm);
        return;
    }
    if (!drawable(vm))
    {
        return;
    }

    fx s, c;
    fxSinCos(vm->rotation.z, &s, &c);
    fx ox = vm->pos.x;
    fx oy = vm->pos.y;
    fx cx = (fx(vm->sprite->srcW) * vm->scaleX) / fx(2);
    fx cy = (fx(vm->sprite->srcH) * vm->scaleY) / fx(2);

    const fx lx[4] = {-cx, cx, -cx, cx};
    const fx ly[4] = {-cy, -cy, cy, cy};
    fx xs[4], ys[4];
    for (int i = 0; i < 4; i++)
    {
        xs[i] = lx[i] * c + ly[i] * s + ox;
        ys[i] = fx(0) - lx[i] * s + ly[i] * c + oy;
    }
    if (vm->flags & AnmVmFlag_AnchorLeft)
    {
        for (int i = 0; i < 4; i++)
        {
            xs[i] += cx;
        }
    }
    if (vm->flags & AnmVmFlag_AnchorTop)
    {
        for (int i = 0; i < 4; i++)
        {
            ys[i] += cy;
        }
    }
    emit(vm, xs, ys);
}

void AnmManager::DrawFacingCamera(const AnmVm *vm)
{
    DrawNoRotation(vm);
}
