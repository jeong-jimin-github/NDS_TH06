// Player shot tables, transcribed from the decompilation by tools/gen_shotdata.py.
//
// EoSD picks a rank table by power level, then walks its entries every frame;
// an entry fires when `framesSinceLastBullet % waitBetweenBullets == bulletFrame`.
#pragma once

#include "fx.h"

enum PlayerBulletType
{
    PBULLET_TYPE_0 = 0,
    PBULLET_TYPE_1 = 1,
    PBULLET_TYPE_2 = 2,
    PBULLET_TYPE_LASER = 3,
};

struct ShotBullet
{
    i16 waitBetweenBullets;
    i16 bulletFrame;
    fx motionX, motionY;   // offset from the spawn point
    fx sizeX, sizeY;       // damage box
    fx direction;          // radians
    fx velocity;
    u16 damage;
    u8 spawnPositionIdx;   // 0 = player centre, 1/2 = the two orbs
    u8 bulletType;
    i16 anmScriptIdx;
    i16 soundIdx;
};

struct ShotPower
{
    i32 numBullets;
    i32 power;             // this table applies while currentPower < power
    const ShotBullet *bullets;
};

extern const ShotPower g_CharacterPowerDataReimuA[9];
extern const ShotPower g_CharacterPowerDataReimuB[9];
extern const ShotPower g_CharacterPowerDataMarisaA[9];
extern const ShotPower g_CharacterPowerDataMarisaB[9];
