// Enemy bullets and lasers.
//
// EoSD's Bullet embeds five AnmVms (the bullet plus four spawn-effect variants),
// which at 640 bullets would cost 944 KiB on a 4 MiB machine.  Only one spawn
// effect is ever live at a time, so this keeps two: the bullet and whichever
// effect its flags selected.
#pragma once

#include "anm.h"
#include "fx.h"

#define BULLET_MAX 640
#define LASER_MAX 48

enum BulletAimMode
{
    FAN_AIMED = 0,
    FAN,
    CIRCLE_AIMED,
    CIRCLE,
    OFFSET_CIRCLE_AIMED,
    OFFSET_CIRCLE,
    RANDOM_ANGLE,
    RANDOM_SPEED,
    RANDOM,
};

enum BulletState
{
    BSTATE_FREE = 0,
    BSTATE_ACTIVE = 1,
    BSTATE_SPAWNING = 2,
};

// The shooter description an ECL instruction fills in before firing.
struct EnemyBulletShooter
{
    i16 sprite;
    i16 spriteOffset;
    fxVec3 position;
    fx angle1, angle2;
    fx speed1, speed2;
    fx exFloats[4];
    i32 exInts[4];
    i16 count1, count2;
    u16 aimMode;
    u32 flags;
    i16 sfx;

    void Clear(void);
};

struct EnemyLaserShooter
{
    i16 sprite;
    i16 spriteOffset;
    fxVec3 position;
    fx angle, speed;
    fx startOffset, endOffset, startLength, width;
    i32 startTime, duration, stopTime, grazeDelay;
    u16 type;
    u32 flags;

    void Clear(void);
};

struct Bullet
{
    AnmVm vm;          // the bullet sprite
    AnmVm spawnVm;     // the spawn flash, only live while state == BSTATE_SPAWNING
    fxVec3 pos;
    fxVec3 velocity;
    fxVec3 accel;      // "ex4" acceleration
    fx speed;
    fx angle;
    fx dirChangeSpeed;
    fx dirChangeRotation;
    fx exFloat0, exFloat1;
    i32 exInt0;
    i32 dirChangeInterval;
    i16 dirChangeNumTimes;
    i16 dirChangeMaxTimes;
    i32 timer;
    u16 exFlags;
    i16 spriteOffset;
    u8 state;
    u8 isGrazed;
    u8 bulletType;
};

struct Laser
{
    AnmVm vm;
    fxVec3 pos;
    fx angle, speed;
    fx startOffset, endOffset, startLength, width;
    i32 startTime, duration, endTime, grazeDelay, grazeInterval;
    i32 timer;
    u16 flags;
    i16 color;
    u8 state;
    u8 inUse;
};

struct BulletManager
{
    Bullet bullets[BULLET_MAX];
    Laser lasers[LASER_MAX];
    i32 nextBulletIndex;
    i32 liveCount;
    i32 time;

    bool Load(void);
    void Reset(void);
    void Update(void);
    void Draw(void);

    void RemoveAllBullets(bool turnIntoItem);
    void TurnAllBulletsIntoPoints(void);
    i32 DespawnBullets(i32 maxBonusScore, bool awardPoints);

    bool SpawnBulletPattern(const EnemyBulletShooter *props);
    Laser *SpawnLaserPattern(const EnemyLaserShooter *props);

  private:
    bool SpawnSingleBullet(const EnemyBulletShooter *props, i32 idx1, i32 idx2, fx aimAngle);
};

extern BulletManager g_BulletManager;
