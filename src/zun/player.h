// The player: movement, focus orbs, shot firing, collision, death and bombs.
//
// All player/enemy/bullet/item positions are *playfield-relative* (0..384 x
// 0..448), exactly as upstream; the (32,16) offset to 640x480 screen space is
// applied at draw time.
#pragma once

#include "anm.h"
#include "fx.h"
#include "shotdata.h"

#define PLAYER_MAX_BULLETS 80
#define PLAYER_BOMB_REGIONS 16

enum PlayerState
{
    PLAYER_STATE_ALIVE = 0,
    PLAYER_STATE_SPAWNING,
    PLAYER_STATE_DEAD,
    PLAYER_STATE_INVULNERABLE,
};

enum OrbState
{
    ORB_HIDDEN = 0,
    ORB_UNFOCUSED,
    ORB_FOCUSING,
    ORB_FOCUSED,
    ORB_UNFOCUSING,
};

enum PlayerBulletState
{
    PB_UNUSED = 0,
    PB_FIRED,
};

enum PlayerDirection
{
    MOVEMENT_NONE = 0,
    MOVEMENT_UP,
    MOVEMENT_DOWN,
    MOVEMENT_LEFT,
    MOVEMENT_RIGHT,
    MOVEMENT_UP_LEFT,
    MOVEMENT_UP_RIGHT,
    MOVEMENT_DOWN_LEFT,
    MOVEMENT_DOWN_RIGHT,
};

struct PlayerBullet
{
    AnmVm sprite;
    fxVec3 position;
    fxVec2 velocity;
    fx sizeX, sizeY;
    fx sidewaysMotion;
    fx speed;
    fx direction;
    i16 timer;
    i16 damage;
    i8 state;
    i8 bulletType;
    i8 laserIdx;
    i8 spawnPositionIdx;
};

// A rectangular damage/clear region opened by a bomb.
struct BombRect
{
    fx x, y, w, h;
};

struct Player
{
    AnmVm playerSprite;
    AnmVm orbsSprite[2];

    fxVec3 positionCenter;
    fxVec3 hitboxTopLeft, hitboxBottomRight;
    fxVec3 grabItemTopLeft, grabItemBottomRight;
    fxVec3 hitboxSize, grabItemSize;
    fxVec3 orbsPosition[2];

    PlayerBullet bullets[PLAYER_MAX_BULLETS];
    BombRect bombProjectiles[PLAYER_BOMB_REGIONS];
    i32 bombRegionDamage[PLAYER_BOMB_REGIONS];

    // Shot tables for the selected character, chosen once at Reset().
    const ShotPower *powerData;
    fx moveSpeed, moveSpeedFocus, diagSpeed, diagSpeedFocus;

    i32 laserTimer[2];
    i32 respawnTimer;
    i32 bulletGracePeriod;
    i32 invulnerabilityTimer;
    i32 fireBulletTimer;
    i32 focusMovementTimer;

    i8 playerState;
    i8 orbState;
    bool isFocus;
    PlayerDirection playerDirection;
    fx previousHorizontalSpeed;
    fx previousVerticalSpeed;
    fxVec3 positionOfLastEnemyHit;

    bool bombInUse;
    i32 bombTimer;
    i32 bombDuration;

    bool Load(void);
    void Reset(void);
    void Update(void);
    void Draw(void);

    void HandleInputs(void);
    void UpdateBullets(void);
    void UpdateFireTimer(void);
    void SpawnBullets(u32 timer);
    void UpdateBomb(void);
    void StartBomb(void);

    // Collision, all in playfield space.  Return values follow the original:
    //   CheckGraze          0 miss, 1 grazed, 2 erased by a bomb
    //   CalcKillBoxCollision 0 miss, 1 hit (player dies if alive), 2 bomb-erased
    //   CalcItemBoxCollision 0 miss, 1 inside the item-grab box
    int CheckGraze(const fxVec3 *center, const fxVec3 *size);
    int CalcKillBoxCollision(const fxVec3 *center, const fxVec3 *size);
    int CalcItemBoxCollision(const fxVec3 *center, const fxVec3 *size) const;
    // Damage from player shots to an enemy box; returns total damage dealt.
    int CalcDamageToEnemy(const fxVec3 *enemyPos, const fxVec3 *enemySize);

    void ScoreGraze(const fxVec3 *center);
    void Die(void);

    fx AngleToPlayer(const fxVec3 *pos) const;
    bool IsAlive(void) const
    {
        return playerState == PLAYER_STATE_ALIVE || playerState == PLAYER_STATE_INVULNERABLE;
    }
};

extern Player g_Player;
