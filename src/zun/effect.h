// Particle effects: hit sparks, graze flashes, enemy deaths and player deaths.
//
// EoSD drives these from etama4's particle scripts; each effect kind maps to one
// of those scripts plus a spawn pattern.
#pragma once

#include "anm.h"
#include "fx.h"

#define EFFECT_MAX 192

enum EffectKind
{
    EFFECT_HIT = 0,       // player shot connecting
    EFFECT_GRAZE,         // bullet grazed
    EFFECT_SPARK,         // generic white burst
    EFFECT_ENEMY_DEATH,   // enemy destroyed
    EFFECT_DEATH,         // player destroyed
    EFFECT_ITEM_GLOW,
    EFFECT_KIND_COUNT,
};

struct Effect
{
    AnmVm vm;
    fxVec3 pos;
    fxVec3 velocity;
    i16 timer;
    i16 lifetime;
    u8 inUse;
};

struct EffectManager
{
    Effect effects[EFFECT_MAX];
    i32 nextIndex;
    i32 liveCount;

    bool Load(void);
    void Reset(void);
    void SpawnParticles(EffectKind kind, const fxVec3 *pos, int count, u32 color);
    void Update(void);
    void Draw(void);
};

extern EffectManager g_EffectManager;
