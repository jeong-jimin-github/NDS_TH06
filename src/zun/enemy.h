// Enemies and the ECL script VM that drives them.
//
// ECL is EoSD's enemy bytecode: a table of subroutines plus a stage timeline
// that spawns enemies over time.  The data is used in its original binary layout
// (see fxFromIeee in fx.h for why the floats are converted on read).
//
// Upstream allows 257 enemies of 3.7 KiB each -- 978 KiB, a quarter of the DS's
// RAM.  With AnmVm at 184 bytes and a 96-enemy cap this lands near 230 KiB;
// EoSD's own stages never come close to 96 concurrent enemies.
#pragma once

#include "anm.h"
#include "bullet.h"
#include "fx.h"

#define ENEMY_MAX 96
#define ENEMY_VM_SLOTS 8
#define ECL_STACK_DEPTH 8
#define ENEMY_LASER_SLOTS 8

struct Enemy;

// ---------------------------------------------------------------- raw ECL ----
#pragma pack(push, 1)
struct EclRawHeader
{
    i16 subCount;
    i16 mainCount;
    u32 timelineOffsets[3];
    u32 subOffsets[1]; // subCount entries
};

struct EclRawInstr
{
    i32 time;
    i16 opCode;
    i16 offsetToNext;
    u8 unk8;
    u8 skipForDifficulty; // bit per difficulty: 1 = skip
    u8 unkA, unkB;
    u8 args[];
};

struct EclTimelineInstr
{
    i16 time;
    i16 arg0;
    i16 opCode;
    i16 size;
    u8 args[];
};
#pragma pack(pop)

static inline const EclRawInstr *eclNext(const EclRawInstr *i)
{
    return (const EclRawInstr *)((const u8 *)i + i->offsetToNext);
}

// ------------------------------------------------------------- ECL context ---
struct EclContext
{
    const EclRawInstr *currentInstr;
    i32 time;
    i32 vars[8];   // ECL_VAR_I32_0..3 and I32_4..7
    fx floats[4];  // ECL_VAR_F32_0..3
    i32 compareRegister;
    i16 subId;
};

// ------------------------------------------------------------------ enemy ----
struct EnemyFlags
{
    u8 active : 1;
    u8 isBoss : 1;
    u8 noCollision : 1;
    u8 invincible : 1;
    u8 clampPos : 1;
    u8 noDeathAnim : 1;
    u8 invisible : 1;
    u8 interactable : 1;
};

struct Enemy
{
    AnmVm primaryVm;
    AnmVm vms[ENEMY_VM_SLOTS];

    EclContext ctx;
    EclContext stack[ECL_STACK_DEPTH];
    i32 stackDepth;

    fxVec3 position;
    fxVec3 hitboxSize;
    fxVec3 axisSpeed;
    fx angle, angularVelocity, speed, acceleration;
    fxVec3 shootOffset;

    // Timed interpolated moves (MOVEPOSITIONTIME* / MOVETIME*).
    fxVec3 moveInterpStart;
    fxVec3 moveInterpEnd;
    i32 moveInterpTimer;
    i32 moveInterpTime;
    u8 moveInterpMode;   // 0 linear, 1 decel, 2 accel, +8 = speed interpolation
    fx moveSpeedStart, moveSpeedEnd;
    fx moveAngleStart, moveAngleEnd;

    fxVec2 lowerMoveLimit, upperMoveLimit;
    bool moveLimitEnabled;

    i32 life, maxLife, score;
    i32 bossTimer;
    u32 color;

    EnemyBulletShooter bulletProps;
    EnemyLaserShooter laserProps;
    Laser *lasers[ENEMY_LASER_SLOTS];
    i32 laserStore;

    i32 shootInterval;
    i32 shootIntervalTimer;
    bool shootEnabled;

    i32 interrupts[8];
    i32 runInterrupt;
    i32 deathCallbackSub;
    i32 lifeCallbackThreshold, lifeCallbackSub;
    i32 timerCallbackThreshold, timerCallbackSub;

    fx bulletRankSpeedLow, bulletRankSpeedHigh;
    i16 bulletRankAmount1Low, bulletRankAmount1High;
    i16 bulletRankAmount2Low, bulletRankAmount2High;

    u8 deathAnm1, deathAnm2, deathAnm3;
    i8 itemDrop;
    u8 bossId;
    EnemyFlags flags;

    // ECL helpers, mirroring Enemy.hpp.
    i32 BulletRankAmount1(i32 scale) const;
    i32 BulletRankAmount2(i32 scale) const;
    fx BulletRankSpeed(fx scale) const;
    i32 ShootIntervalScaled(i32 scale) const;

    void Move(void);
    void ClampPos(void);
    void Despawn(void);
    bool HandleLifeCallback(void);
    bool HandleTimerCallback(void);
};

// --------------------------------------------------------------- manager -----
struct EnemyManager
{
    Enemy enemies[ENEMY_MAX];
    Enemy *bosses[8];
    i32 liveCount;

    // ECL file
    void *eclBlob;
    const EclRawHeader *eclHeader;
    const EclRawInstr **subTable;
    const EclTimelineInstr *timeline;
    const EclTimelineInstr *timelineInstr;
    i32 timelineTime;

    // Spellcard state
    bool spellcardActive;
    bool spellcardCapturing;
    bool spellcardUsedBomb;
    i32 spellcardId;
    i32 spellcardScore;

    // Enemies spawned without an explicit drop (itemDrop < 0) drop one item out
    // of every three kills, walking a fixed 32-entry table.  Both cursors start
    // at a random offset, seeded once per stage.
    u16 randomItemSpawnIndex;
    u16 randomItemTableIndex;

    bool LoadStage(int stage);
    void Reset(void);
    void Update(void);
    void Draw(void);

    Enemy *SpawnEnemy(i32 eclSubId, const fxVec3 *pos, i16 life, i16 itemDrop, i32 score);
    void RunTimeline(void);
    bool CallEclSub(EclContext *ctx, i16 subId) const;
    // Returns true when the enemy should stop running this frame.
    bool RunEcl(Enemy *e);

    void KillAll(void);
    bool TimelineFinished(void) const
    {
        return timelineInstr == NULL || timelineInstr->time < 0;
    }
    void OnPlayerDeath(void);
    void OnBombUsed(void);
};

extern EnemyManager g_EnemyManager;
