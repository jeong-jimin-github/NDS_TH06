#include "effect.h"

#include "anmidx.h"
#include "gamestate.h"

#include <string.h>

EffectManager g_EffectManager;

// etama4 particle scripts, from AnmIdx.hpp's ANM_SCRIPT_BULLET4_SPAWN_* block.
#define B4(n) (ANM_OFFSET_BULLET4 + (n))

struct EffectDef
{
    u16 script;
    i16 lifetime;
    fx spread;
};

// `lifetime` is a safety cap, not the animation length: the particle really ends
// when its ANM script hits Exit.  Cutting it short at an arbitrary frame count is
// what made explosions look chopped off -- etama4's enemy-death glow (script 6)
// runs 40 frames and the player death glow (script 7) runs 60, so a 24-frame cap
// deleted them mid-fade, at full size.
static const EffectDef kEffects[EFFECT_KIND_COUNT] = {
    /* HIT          */ {B4(13), 60, fx(0.0f)},   // small white particle, 30f script
    /* GRAZE        */ {B4(9), 60, fx(0.6f)},    // white particle, 30f script
    /* SPARK        */ {B4(9), 60, fx(2.2f)},
    /* ENEMY_DEATH  */ {B4(6), 90, fx(0.0f)},    // glow, 40f script
    /* DEATH        */ {B4(7), 120, fx(0.0f)},   // bigger glow, 60f script
    /* ITEM_GLOW    */ {B4(15), 60, fx(0.0f)},
};

bool EffectManager::Load(void)
{
    // etama4 is already loaded by BulletManager; effects only need the manager
    // reset, but keep the entry point so callers do not have to know that.
    Reset();
    return true;
}

void EffectManager::Reset(void)
{
    memset(effects, 0, sizeof(effects));
    nextIndex = 0;
    liveCount = 0;
}

void EffectManager::SpawnParticles(EffectKind kind, const fxVec3 *pos, int count, u32 color)
{
    if (kind < 0 || kind >= EFFECT_KIND_COUNT)
    {
        return;
    }
    const EffectDef *def = &kEffects[kind];

    for (int n = 0; n < count; n++)
    {
        Effect *e = NULL;
        for (int tries = 0; tries < EFFECT_MAX; tries++)
        {
            Effect *cand = &effects[nextIndex];
            nextIndex = (nextIndex + 1) % EFFECT_MAX;
            if (!cand->inUse)
            {
                e = cand;
                break;
            }
        }
        if (!e)
        {
            return;
        }
        memset(e, 0, sizeof(*e));
        e->inUse = 1;
        e->pos = *pos;
        e->timer = 0;
        e->lifetime = def->lifetime;
        if (def->spread.v != 0)
        {
            fx ang = fx::raw((i32)g_Rng.GetRandomU16InRange((u16)FX_2PI.v));
            fx s, c;
            fxSinCos(ang, &s, &c);
            fx sp = def->spread * fx::raw(g_Rng.GetRandomU16InRange(4096));
            e->velocity = fxVec3(c * sp, s * sp, fx(0));
        }
        g_AnmManager.SetAndExecuteScriptIdx(&e->vm, def->script);
        e->vm.color = color;
    }
}

void EffectManager::Update(void)
{
    liveCount = 0;
    for (int i = 0; i < EFFECT_MAX; i++)
    {
        Effect *e = &effects[i];
        if (!e->inUse)
        {
            continue;
        }
        e->pos.x += e->velocity.x;
        e->pos.y += e->velocity.y;
        // Slight drag so bursts settle rather than fly off.
        e->velocity.x = e->velocity.x * fx(0.92f);
        e->velocity.y = e->velocity.y * fx(0.92f);
        e->timer++;
        if (e->timer >= e->lifetime || g_AnmManager.ExecuteScript(&e->vm))
        {
            e->inUse = 0;
            continue;
        }
        liveCount++;
    }
}

void EffectManager::Draw(void)
{
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);
    for (int i = 0; i < EFFECT_MAX; i++)
    {
        Effect *e = &effects[i];
        if (!e->inUse)
        {
            continue;
        }
        e->vm.pos.x = ox + e->pos.x;
        e->vm.pos.y = oy + e->pos.y;
        e->vm.pos.z = fx(0.05f);
        g_AnmManager.Draw(&e->vm);
    }
}
