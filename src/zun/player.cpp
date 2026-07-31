#include "player.h"

#include "anmidx.h"
#include "bullet.h"
#include "effect.h"
#include "enemy.h"
#include "gamestate.h"
#include "gui.h"
#include "item.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sound.h"

#include <string.h>

Player g_Player;

// Movement speeds per character/shot, from Player.cpp's g_CharData.
struct CharSpeeds
{
    fx normal, focus;
};
static const CharSpeeds kCharSpeeds[4] = {
    {fx(4.0f), fx(2.0f)},  // Reimu A
    {fx(4.0f), fx(2.0f)},  // Reimu B
    {fx(5.0f), fx(2.5f)},  // Marisa A
    {fx(5.0f), fx(2.5f)},  // Marisa B
};

bool Player::Load(void)
{
    const char *name = (g_GameState.character == 0) ? "player00" : "player01";
    return g_AnmManager.LoadAnm(ANM_FILE_PLAYER, name, ANM_OFFSET_PLAYER);
}

void Player::Reset(void)
{
    memset(bullets, 0, sizeof(bullets));
    memset(bombProjectiles, 0, sizeof(bombProjectiles));

    positionCenter = fxVec3(fx(GAME_REGION_WIDTH / 2), fx(GAME_REGION_HEIGHT - 64), fx(0.49f));
    orbsPosition[0] = positionCenter;
    orbsPosition[1] = positionCenter;

    hitboxSize = fxVec3(fx(1.25f), fx(1.25f), fx(5));
    grabItemSize = fxVec3(fx(12), fx(12), fx(5));

    int cs = GameState::CharacterShotType();
    moveSpeed = kCharSpeeds[cs].normal;
    moveSpeedFocus = kCharSpeeds[cs].focus;
    // Diagonal speed is the orthogonal one divided by sqrt(2).
    diagSpeed = moveSpeed * fx(0.70710678f);
    diagSpeedFocus = moveSpeedFocus * fx(0.70710678f);
    static const ShotPower *kTables[4] = {g_CharacterPowerDataReimuA, g_CharacterPowerDataReimuB,
                                          g_CharacterPowerDataMarisaA, g_CharacterPowerDataMarisaB};
    powerData = kTables[cs];

    playerState = PLAYER_STATE_SPAWNING;
    invulnerabilityTimer = 120;
    orbState = ORB_HIDDEN;
    playerDirection = MOVEMENT_NONE;
    previousHorizontalSpeed = fx(0);
    previousVerticalSpeed = fx(0);
    respawnTimer = 8;
    bulletGracePeriod = 0;
    fireBulletTimer = -1;
    focusMovementTimer = 0;
    laserTimer[0] = laserTimer[1] = 0;
    bombInUse = false;
    bombTimer = 0;

    g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_IDLE);
    g_AnmManager.SetAndExecuteScriptIdx(&orbsSprite[0], ANM_SCRIPT_PLAYER_ORB_LEFT);
    g_AnmManager.SetAndExecuteScriptIdx(&orbsSprite[1], ANM_SCRIPT_PLAYER_ORB_RIGHT);
}

// --------------------------------------------------------------- movement ----
void Player::HandleInputs(void)
{
    fx hSpeed = fx(0), vSpeed = fx(0);

    playerDirection = MOVEMENT_NONE;
    if (IS_PRESSED(TH_BUTTON_UP))
    {
        playerDirection = MOVEMENT_UP;
        if (IS_PRESSED(TH_BUTTON_LEFT))
        {
            playerDirection = MOVEMENT_UP_LEFT;
        }
        if (IS_PRESSED(TH_BUTTON_RIGHT))
        {
            playerDirection = MOVEMENT_UP_RIGHT;
        }
    }
    else if (IS_PRESSED(TH_BUTTON_DOWN))
    {
        playerDirection = MOVEMENT_DOWN;
        if (IS_PRESSED(TH_BUTTON_LEFT))
        {
            playerDirection = MOVEMENT_DOWN_LEFT;
        }
        if (IS_PRESSED(TH_BUTTON_RIGHT))
        {
            playerDirection = MOVEMENT_DOWN_RIGHT;
        }
    }
    else
    {
        if (IS_PRESSED(TH_BUTTON_LEFT))
        {
            playerDirection = MOVEMENT_LEFT;
        }
        if (IS_PRESSED(TH_BUTTON_RIGHT))
        {
            playerDirection = MOVEMENT_RIGHT;
        }
    }
    isFocus = IS_PRESSED(TH_BUTTON_FOCUS) != 0;

    fx ortho = isFocus ? moveSpeedFocus : moveSpeed;
    fx diag = isFocus ? diagSpeedFocus : diagSpeed;
    switch (playerDirection)
    {
    case MOVEMENT_RIGHT:
        hSpeed = ortho;
        break;
    case MOVEMENT_LEFT:
        hSpeed = -ortho;
        break;
    case MOVEMENT_UP:
        vSpeed = -ortho;
        break;
    case MOVEMENT_DOWN:
        vSpeed = ortho;
        break;
    case MOVEMENT_UP_LEFT:
        hSpeed = -diag;
        vSpeed = hSpeed;
        break;
    case MOVEMENT_DOWN_LEFT:
        hSpeed = -diag;
        vSpeed = -hSpeed;
        break;
    case MOVEMENT_UP_RIGHT:
        hSpeed = diag;
        vSpeed = -hSpeed;
        break;
    case MOVEMENT_DOWN_RIGHT:
        hSpeed = diag;
        vSpeed = hSpeed;
        break;
    default:
        break;
    }

    // Banking animation: start/stop scripts fire on direction changes.
    if (hSpeed < fx(0) && previousHorizontalSpeed >= fx(0))
    {
        g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_MOVING_LEFT);
    }
    else if (hSpeed == fx(0) && previousHorizontalSpeed < fx(0))
    {
        g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_STOPPING_LEFT);
    }
    if (hSpeed > fx(0) && previousHorizontalSpeed <= fx(0))
    {
        g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_MOVING_RIGHT);
    }
    else if (hSpeed == fx(0) && previousHorizontalSpeed > fx(0))
    {
        g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_STOPPING_RIGHT);
    }
    previousHorizontalSpeed = hSpeed;
    previousVerticalSpeed = vSpeed;

    positionCenter.x += hSpeed;
    positionCenter.y += vSpeed;

    if (positionCenter.x < fx(0))
    {
        positionCenter.x = fx(0);
    }
    else if (positionCenter.x > fx(GAME_REGION_WIDTH))
    {
        positionCenter.x = fx(GAME_REGION_WIDTH);
    }
    if (positionCenter.y < fx(0))
    {
        positionCenter.y = fx(0);
    }
    else if (positionCenter.y > fx(GAME_REGION_HEIGHT))
    {
        positionCenter.y = fx(GAME_REGION_HEIGHT);
    }

    hitboxTopLeft = positionCenter - hitboxSize;
    hitboxBottomRight = positionCenter + hitboxSize;
    grabItemTopLeft = positionCenter - grabItemSize;
    grabItemBottomRight = positionCenter + grabItemSize;

    // ---- focus orbs -------------------------------------------------------
    orbsPosition[0] = positionCenter;
    orbsPosition[1] = positionCenter;
    fx hOff = fx(0), vOff = fx(0);

    if (g_GameState.currentPower < 8)
    {
        orbState = ORB_HIDDEN;
    }
    else if (orbState == ORB_HIDDEN)
    {
        orbState = ORB_UNFOCUSED;
    }

    switch (orbState)
    {
    case ORB_HIDDEN:
        focusMovementTimer = 0;
        break;

    case ORB_UNFOCUSED:
        hOff = fx(24);
        focusMovementTimer = 0;
        if (isFocus)
        {
            orbState = ORB_FOCUSING;
        }
        break;

    case ORB_FOCUSING: {
        focusMovementTimer++;
        fx t = fx(focusMovementTimer) / fx(8);
        vOff = (fx(1) - t) * fx(32) - fx(32);
        hOff = fx(-16) * (t * t) + fx(24);
        if (focusMovementTimer >= 8)
        {
            orbState = ORB_FOCUSED;
        }
        if (!isFocus)
        {
            orbState = ORB_UNFOCUSING;
            focusMovementTimer = 8 - focusMovementTimer;
        }
        break;
    }

    case ORB_FOCUSED:
        hOff = fx(8);
        vOff = fx(-32);
        focusMovementTimer = 0;
        if (!isFocus)
        {
            orbState = ORB_UNFOCUSING;
        }
        break;

    case ORB_UNFOCUSING: {
        focusMovementTimer++;
        fx t = fx(focusMovementTimer) / fx(8);
        vOff = fx(32) * t - fx(32);
        hOff = fx(-16) * (fx(1) - t * t) + fx(24);
        if (focusMovementTimer >= 8)
        {
            orbState = ORB_UNFOCUSED;
        }
        if (isFocus)
        {
            orbState = ORB_FOCUSING;
            focusMovementTimer = 8 - focusMovementTimer;
        }
        break;
    }
    default:
        break;
    }

    orbsPosition[0].x -= hOff;
    orbsPosition[1].x += hOff;
    orbsPosition[0].y += vOff;
    orbsPosition[1].y += vOff;

    if (IS_PRESSED(TH_BUTTON_SHOOT) && fireBulletTimer < 0)
    {
        fireBulletTimer = 0;
    }
}

// ------------------------------------------------------------- shot firing ---
void Player::UpdateFireTimer(void)
{
    if (fireBulletTimer < 0)
    {
        return;
    }
    if (!IS_PRESSED(TH_BUTTON_SHOOT))
    {
        fireBulletTimer = -1;
        return;
    }
    SpawnBullets((u32)fireBulletTimer);
    fireBulletTimer++;
}

void Player::SpawnBullets(u32 timer)
{
    // Pick the rank table for the current power level.
    const ShotPower *pd = powerData;
    while (g_GameState.currentPower >= pd->power)
    {
        pd++;
    }

    int entry = 0;
    for (int i = 0; i < PLAYER_MAX_BULLETS && entry < pd->numBullets; i++)
    {
        PlayerBullet *b = &bullets[i];
        if (b->state != PB_UNUSED)
        {
            continue;
        }
        // Try successive table entries until one fires into this free slot.
        while (entry < pd->numBullets)
        {
            const ShotBullet *sb = &pd->bullets[entry];
            bool fire = false;
            if (sb->bulletType == PBULLET_TYPE_LASER)
            {
                int li = sb->bulletFrame & 1;
                if (laserTimer[li] == 0)
                {
                    laserTimer[li] = sb->waitBetweenBullets;
                    b->laserIdx = (i8)li;
                    b->spawnPositionIdx = (i8)sb->spawnPositionIdx;
                    b->sidewaysMotion = sb->motionX;
                    fire = true;
                }
            }
            else if (sb->waitBetweenBullets > 0 && (i32)(timer % sb->waitBetweenBullets) == sb->bulletFrame)
            {
                fire = true;
            }

            if (!fire)
            {
                entry++;
                continue;
            }

            g_AnmManager.SetAndExecuteScriptIdx(&b->sprite, sb->anmScriptIdx);
            b->position = (sb->spawnPositionIdx == 0) ? positionCenter : orbsPosition[sb->spawnPositionIdx - 1];
            b->position.x += sb->motionX;
            b->position.y += sb->motionY;
            b->position.z = fx(0.495f);
            b->sizeX = sb->sizeX;
            b->sizeY = sb->sizeY;
            b->direction = sb->direction;
            b->speed = sb->velocity;
            fx s, c;
            fxSinCos(sb->direction, &s, &c);
            b->velocity.x = c * sb->velocity;
            b->velocity.y = s * sb->velocity;
            b->timer = 0;
            b->damage = (i16)sb->damage;
            b->bulletType = (i8)sb->bulletType;
            b->spawnPositionIdx = (i8)sb->spawnPositionIdx;
            b->state = PB_FIRED;
            b->sprite.pos = b->position;
            if (sb->soundIdx >= 0)
            {
                snd::queue((SfxId)sb->soundIdx);
            }
            entry++;
            break;
        }
    }
}

void Player::UpdateBullets(void)
{
    for (int i = 0; i < 2; i++)
    {
        if (laserTimer[i] != 0)
        {
            laserTimer[i]--;
        }
    }

    for (int i = 0; i < PLAYER_MAX_BULLETS; i++)
    {
        PlayerBullet *b = &bullets[i];
        if (b->state == PB_UNUSED)
        {
            continue;
        }

        switch (b->bulletType)
        {
        case PBULLET_TYPE_1:
            // Homing amulets: steer toward the last enemy the player hit, and
            // otherwise accelerate up to speed 10.
            if (positionOfLastEnemyHit.x > fx(-100) && b->timer < 40)
            {
                fxVec2 v(positionOfLastEnemyHit.x - b->position.x, positionOfLastEnemyHit.y - b->position.y);
                fx len = fxSqrt(v.x * v.x + v.y * v.y) / (b->speed / fx(4));
                if (len < fx(1))
                {
                    len = fx(1);
                }
                v.x = v.x / len + b->velocity.x;
                v.y = v.y / len + b->velocity.y;
                fx mag = fxSqrt(v.x * v.x + v.y * v.y);
                if (mag.v <= 0)
                {
                    mag = fx(1);
                }
                b->speed = fxMin(mag, fx(10));
                if (b->speed < fx(1))
                {
                    b->speed = fx(1);
                }
                b->velocity.x = (v.x * b->speed) / mag;
                b->velocity.y = (v.y * b->speed) / mag;
            }
            else if (b->speed < fx(10))
            {
                b->speed += fx(0.33333333f);
                fx mag = fxSqrt(b->velocity.x * b->velocity.x + b->velocity.y * b->velocity.y);
                if (mag.v > 0)
                {
                    b->velocity.x = b->velocity.x * b->speed / mag;
                    b->velocity.y = b->velocity.y * b->speed / mag;
                }
            }
            break;

        case PBULLET_TYPE_2:
            b->velocity.y -= fx(0.3f);
            break;

        case PBULLET_TYPE_LASER:
            // Marisa B's lasers stay attached to the orbs and stretch to the top.
            if (laserTimer[b->laserIdx] == 70 || laserTimer[b->laserIdx] == 1)
            {
                b->sprite.pendingInterrupt = 1;
            }
            b->position = orbsPosition[b->spawnPositionIdx - 1];
            b->position.x += b->sidewaysMotion;
            b->position.y = b->position.y / fx(2);
            b->position.z = fx(0.44f);
            b->sprite.scaleY = (b->position.y * fx(2)) / fx(14);
            b->sizeY = b->position.y * fx(2);
            if (laserTimer[b->laserIdx] == 0)
            {
                b->state = PB_UNUSED;
                continue;
            }
            break;
        default:
            break;
        }

        b->position.x += b->velocity.x;
        b->position.y += b->velocity.y;
        b->sprite.pos = b->position;

        if (b->bulletType != PBULLET_TYPE_LASER &&
            !g_GameState.IsInBounds(b->position.x, b->position.y, b->sizeX, b->sizeY))
        {
            b->state = PB_UNUSED;
            continue;
        }
        if (g_AnmManager.ExecuteScript(&b->sprite))
        {
            b->state = PB_UNUSED;
        }
        b->timer++;
    }
}

// ------------------------------------------------------------------ bombs ----
void Player::StartBomb(void)
{
    g_GameState.bombsUsed++;
    g_GameState.bombsRemaining--;
    g_Gui.MarkBombsDirty();
    bombInUse = true;
    bombTimer = 0;
    bombDuration = 180;
    g_GameState.DecreaseSubrank(200);
    g_EnemyManager.OnBombUsed();
    snd::queue((SfxId)(SFX_BOMB_A + (GameState::CharacterShotType() & 1)));
}

// The four bombs.  BombData.cpp drives these with per-character ANM set-pieces;
// what is reproduced here is their *shape* -- where and when damage regions open
// -- since that is what determines coverage and therefore how each bomb plays.
//
//   Reimu A  Fantasy Seal: six orbs orbit outward and each sweeps its own region.
//   Reimu B  Evil Sealing Circle: one large circle centred on the player.
//   Marisa A Stardust Reverie: a wide sweep that follows the player.
//   Marisa B Master Spark: a full-height beam from the player upwards.
void Player::UpdateBomb(void)
{
    bombTimer++;
    if (bombTimer >= bombDuration)
    {
        bombInUse = false;
        invulnerabilityTimer = 60;
        playerState = PLAYER_STATE_INVULNERABLE;
        return;
    }

    fx t = fx(bombTimer) / fx(bombDuration);
    int shot = GameState::CharacterShotType();

    switch (shot)
    {
    case 0: // Reimu A: six orbs spiralling out from the player
    {
        fx radius = fxMin(fx(bombTimer) * fx(2.2f), fx(190));
        for (int i = 0; i < 6; i++)
        {
            fx ang = FX_2PI * fx(i) / fx(6) + fx(bombTimer) * fx(0.06f);
            fx s, c;
            fxSinCos(ang, &s, &c);
            bombProjectiles[i].x = positionCenter.x + c * radius;
            bombProjectiles[i].y = positionCenter.y + s * radius;
            bombProjectiles[i].w = fx(88);
            bombProjectiles[i].h = fx(88);
            bombRegionDamage[i] = 6;
        }
        break;
    }

    case 1: // Reimu B: one growing sealing circle
    {
        fx size = fxMin(fx(bombTimer) * fx(5), fx(300));
        bombProjectiles[0].x = positionCenter.x;
        bombProjectiles[0].y = positionCenter.y;
        bombProjectiles[0].w = size;
        bombProjectiles[0].h = size;
        bombRegionDamage[0] = 10;
        break;
    }

    case 2: // Marisa A: a wide horizontal sweep tracking the player
    {
        fx height = fxMin(fx(bombTimer) * fx(6), fx(200));
        bombProjectiles[0].x = fx(GAME_REGION_WIDTH / 2);
        bombProjectiles[0].y = positionCenter.y;
        bombProjectiles[0].w = fx(GAME_REGION_WIDTH);
        bombProjectiles[0].h = height;
        bombRegionDamage[0] = 7;
        break;
    }

    default: // Marisa B: Master Spark, a beam from the player to the top
    {
        fx width = fxMin(fx(bombTimer) * fx(4), fx(150));
        // The beam charges for the first quarter, then fires.
        if (t > fx(0.25f))
        {
            bombProjectiles[0].x = positionCenter.x;
            bombProjectiles[0].y = positionCenter.y / fx(2);
            bombProjectiles[0].w = width;
            bombProjectiles[0].h = positionCenter.y + fx(64);
            bombRegionDamage[0] = 12;
        }
        break;
    }
    }

    if (playerState == PLAYER_STATE_ALIVE)
    {
        invulnerabilityTimer = 30;
    }
}

// ------------------------------------------------------------- collision -----
int Player::CheckGraze(const fxVec3 *center, const fxVec3 *size)
{
    fx left = center->x - size->x / fx(2) - fx(20);
    fx top = center->y - size->y / fx(2) - fx(20);
    fx right = center->x + size->x / fx(2) + fx(20);
    fx bottom = center->y + size->y / fx(2) + fx(20);

    for (int i = 0; i < PLAYER_BOMB_REGIONS; i++)
    {
        const BombRect *r = &bombProjectiles[i];
        if (r->w.v == 0)
        {
            continue;
        }
        fx bl = r->x - r->w / fx(2), bt = r->y - r->h / fx(2);
        fx br = r->x + r->w / fx(2), bb = r->y + r->h / fx(2);
        if (!(bl > right || br < left || bt > bottom || bb < top))
        {
            return 2;
        }
    }

    if (playerState == PLAYER_STATE_DEAD || playerState == PLAYER_STATE_SPAWNING)
    {
        return 0;
    }
    if (hitboxTopLeft.x > right || hitboxBottomRight.x < left || hitboxTopLeft.y > bottom ||
        hitboxBottomRight.y < top)
    {
        return 0;
    }
    ScoreGraze(center);
    return 1;
}

int Player::CalcKillBoxCollision(const fxVec3 *center, const fxVec3 *size)
{
    fx left = center->x - size->x / fx(2);
    fx top = center->y - size->y / fx(2);
    fx right = center->x + size->x / fx(2);
    fx bottom = center->y + size->y / fx(2);

    for (int i = 0; i < PLAYER_BOMB_REGIONS; i++)
    {
        const BombRect *r = &bombProjectiles[i];
        if (r->w.v == 0)
        {
            continue;
        }
        fx bl = r->x - r->w / fx(2), bt = r->y - r->h / fx(2);
        fx br = r->x + r->w / fx(2), bb = r->y + r->h / fx(2);
        if (!(bl > right || br < left || bt > bottom || bb < top))
        {
            return 2;
        }
    }
    if (hitboxTopLeft.x > right || hitboxTopLeft.y > bottom || hitboxBottomRight.x < left ||
        hitboxBottomRight.y < top)
    {
        return 0;
    }
    if (playerState != PLAYER_STATE_ALIVE)
    {
        return 1;
    }
    Die();
    return 1;
}

int Player::CalcItemBoxCollision(const fxVec3 *center, const fxVec3 *size) const
{
    if (playerState != PLAYER_STATE_ALIVE && playerState != PLAYER_STATE_INVULNERABLE)
    {
        return 0;
    }
    fx left = center->x - size->x / fx(2);
    fx top = center->y - size->y / fx(2);
    fx right = center->x + size->x / fx(2);
    fx bottom = center->y + size->y / fx(2);
    if (grabItemTopLeft.x > right || grabItemBottomRight.x < left || grabItemTopLeft.y > bottom ||
        grabItemBottomRight.y < top)
    {
        return 0;
    }
    return 1;
}

int Player::CalcDamageToEnemy(const fxVec3 *enemyPos, const fxVec3 *enemySize)
{
    fx left = enemyPos->x - enemySize->x / fx(2);
    fx top = enemyPos->y - enemySize->y / fx(2);
    fx right = enemyPos->x + enemySize->x / fx(2);
    fx bottom = enemyPos->y + enemySize->y / fx(2);

    int damage = 0;

    // Bomb regions damage enemies continuously while they overlap.
    for (int i = 0; i < PLAYER_BOMB_REGIONS; i++)
    {
        const BombRect *r = &bombProjectiles[i];
        if (r->w.v == 0)
        {
            continue;
        }
        fx bl = r->x - r->w / fx(2), bt = r->y - r->h / fx(2);
        fx br = r->x + r->w / fx(2), bb = r->y + r->h / fx(2);
        if (!(bl > right || br < left || bt > bottom || bb < top))
        {
            damage += bombRegionDamage[i];
        }
    }

    for (int i = 0; i < PLAYER_MAX_BULLETS; i++)
    {
        PlayerBullet *b = &bullets[i];
        if (b->state != PB_FIRED)
        {
            continue;
        }
        fx pl = b->position.x - b->sizeX / fx(2);
        fx pt = b->position.y - b->sizeY / fx(2);
        fx pr = b->position.x + b->sizeX / fx(2);
        fx pb = b->position.y + b->sizeY / fx(2);
        if (pl > right || pr < left || pt > bottom || pb < top)
        {
            continue;
        }
        damage += b->damage;
        positionOfLastEnemyHit = *enemyPos;
        g_EffectManager.SpawnParticles(EFFECT_HIT, &b->position, 1, 0xFFFFFFFF);
        if (b->bulletType != PBULLET_TYPE_LASER)
        {
            b->state = PB_UNUSED;
        }
    }
    return damage;
}

void Player::ScoreGraze(const fxVec3 *center)
{
    if (!bombInUse)
    {
        g_GameState.OnGraze();
        g_Gui.MarkGrazeDirty();
    }
    fxVec3 p((positionCenter.x + center->x) / fx(2), (positionCenter.y + center->y) / fx(2), fx(0));
    g_EffectManager.SpawnParticles(EFFECT_GRAZE, &p, 1, 0xFFFFFFFF);
}

void Player::Die(void)
{
    g_EnemyManager.OnPlayerDeath();
    g_EffectManager.SpawnParticles(EFFECT_DEATH, &positionCenter, 1, 0xFF6080FF);
    g_EffectManager.SpawnParticles(EFFECT_SPARK, &positionCenter, 16, 0xFFFFFFFF);
    playerState = PLAYER_STATE_DEAD;
    invulnerabilityTimer = 0;
    snd::queue(SFX_PLAYER_DEATH);
    g_GameState.deaths++;
    laserTimer[0] = laserTimer[1] = 2;
    respawnTimer = 8;
}

fx Player::AngleToPlayer(const fxVec3 *pos) const
{
    return fxAtan2(positionCenter.y - pos->y, positionCenter.x - pos->x);
}

// ------------------------------------------------------------------ frame ----
void Player::Update(void)
{
    if (g_GameState.isTimeStopped)
    {
        return;
    }

    for (int i = 0; i < PLAYER_BOMB_REGIONS; i++)
    {
        bombProjectiles[i].w = fx(0);
    }

    if (bombInUse)
    {
        UpdateBomb();
    }
    else if (respawnTimer != 0 && g_GameState.bombsRemaining > 0 && WAS_PRESSED(TH_BUTTON_BOMB))
    {
        StartBomb();
    }

    if (playerState == PLAYER_STATE_DEAD)
    {
        if (respawnTimer != 0)
        {
            respawnTimer--;
            if (respawnTimer == 0)
            {
                // Dropped power on death, exactly as upstream.
                g_GameState.powerItemCountForScore = 0;
                if (g_GameState.livesRemaining > 0)
                {
                    g_ItemManager.SpawnItem(&positionCenter, ITEM_POWER_BIG, 2);
                    for (int i = 0; i < 5; i++)
                    {
                        g_ItemManager.SpawnItem(&positionCenter, ITEM_POWER_SMALL, 2);
                    }
                    g_GameState.currentPower = (g_GameState.currentPower <= 16) ? 0 : g_GameState.currentPower - 16;
                }
                else
                {
                    for (int i = 0; i < 5; i++)
                    {
                        g_ItemManager.SpawnItem(&positionCenter, ITEM_FULL_POWER, 2);
                    }
                    g_GameState.currentPower = 0;
                    g_GameState.extraLives = -1;
                }
                g_Gui.MarkPowerDirty();
                g_GameState.DecreaseSubrank(1600);
            }
        }
        else
        {
            fx t = fx(invulnerabilityTimer) / fx(30);
            playerSprite.scaleY = fx(3) * t + fx(1);
            playerSprite.scaleX = fx(1) - t;
            u32 a = (u32)((fx(255) - t * fx(255)).toInt());
            playerSprite.color = (a << 24) | 0xFFFFFF;
            playerSprite.flags |= AnmVmFlag_BlendAdditive;
            previousHorizontalSpeed = fx(0);
            previousVerticalSpeed = fx(0);
            if (invulnerabilityTimer >= 30)
            {
                playerState = PLAYER_STATE_SPAWNING;
                positionCenter = fxVec3(fx(GAME_REGION_WIDTH / 2), fx(GAME_REGION_HEIGHT - 64), fx(0.2f));
                invulnerabilityTimer = 0;
                playerSprite.scaleX = fx(3);
                playerSprite.scaleY = fx(3);
                g_AnmManager.SetAndExecuteScriptIdx(&playerSprite, ANM_SCRIPT_PLAYER_IDLE);
                if (g_GameState.livesRemaining > 0)
                {
                    g_GameState.livesRemaining--;
                    g_Gui.MarkLivesDirty();
                    g_GameState.bombsRemaining = 3;
                    g_Gui.MarkBombsDirty();
                }
                bulletGracePeriod = 90;
            }
        }
    }
    else if (playerState == PLAYER_STATE_SPAWNING)
    {
        bulletGracePeriod = 90;
        fx t = fx(1) - fx(invulnerabilityTimer) / fx(30);
        playerSprite.scaleY = fx(2) * t + fx(1);
        playerSprite.scaleX = fx(1) - t;
        playerSprite.flags |= AnmVmFlag_BlendAdditive;
        playerSprite.color = ((u32)(invulnerabilityTimer * 255 / 30) << 24) | 0xFFFFFF;
        respawnTimer = 0;
        if (invulnerabilityTimer >= 30)
        {
            playerState = PLAYER_STATE_INVULNERABLE;
            playerSprite.scaleX = fx(1);
            playerSprite.scaleY = fx(1);
            playerSprite.color = 0xFFFFFFFF;
            playerSprite.flags &= ~AnmVmFlag_BlendAdditive;
            invulnerabilityTimer = 240;
            respawnTimer = 6;
        }
    }

    if (bulletGracePeriod != 0)
    {
        bulletGracePeriod--;
        g_BulletManager.RemoveAllBullets(false);
    }

    if (playerState == PLAYER_STATE_INVULNERABLE)
    {
        invulnerabilityTimer--;
        if (invulnerabilityTimer <= 0)
        {
            playerState = PLAYER_STATE_ALIVE;
            invulnerabilityTimer = 0;
            playerSprite.color = 0xFFFFFFFF;
        }
        else if ((invulnerabilityTimer % 8) < 2)
        {
            playerSprite.color = 0xFF808080;
        }
        else
        {
            playerSprite.color = 0xFFFFFFFF;
        }
    }
    else
    {
        invulnerabilityTimer++;
    }

    if (playerState != PLAYER_STATE_DEAD && playerState != PLAYER_STATE_SPAWNING)
    {
        HandleInputs();
    }

    g_AnmManager.ExecuteScript(&playerSprite);
    UpdateBullets();
    if (orbState != ORB_HIDDEN)
    {
        g_AnmManager.ExecuteScript(&orbsSprite[0]);
        g_AnmManager.ExecuteScript(&orbsSprite[1]);
    }
    positionOfLastEnemyHit = fxVec3(fx(-999), fx(-999), fx(0));
    UpdateFireTimer();
}

void Player::Draw(void)
{
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);

    for (int i = 0; i < PLAYER_MAX_BULLETS; i++)
    {
        PlayerBullet *b = &bullets[i];
        if (b->state == PB_UNUSED)
        {
            continue;
        }
        b->sprite.pos.x = ox + b->position.x;
        b->sprite.pos.y = oy + b->position.y;
        b->sprite.pos.z = b->position.z;
        g_AnmManager.Draw(&b->sprite);
    }

    if (bombInUse)
    {
        // A wash over the playfield plus a bright overlay on each damage region,
        // so the bomb's actual coverage is what the player sees.
        u32 a = (u32)(70 - (bombTimer * 70 / bombDuration));
        gfx::drawRect(ox, oy, ox + fx(GAME_REGION_WIDTH), oy + fx(GAME_REGION_HEIGHT), fx(0.3f),
                      (a << 24) | 0xFFFFC0, gfx::BLEND_ADDITIVE);

        u32 regionAlpha = (u32)(150 - (bombTimer * 100 / bombDuration));
        static const u32 kBombTint[4] = {0xFFF0E0, 0xFFE0F0, 0xF0F0FF, 0xFFFFC0};
        u32 tint = kBombTint[GameState::CharacterShotType() & 3];
        for (int i = 0; i < PLAYER_BOMB_REGIONS; i++)
        {
            const BombRect *r = &bombProjectiles[i];
            if (r->w.v == 0)
            {
                continue;
            }
            gfx::drawRect(ox + r->x - r->w / fx(2), oy + r->y - r->h / fx(2), ox + r->x + r->w / fx(2),
                          oy + r->y + r->h / fx(2), fx(0.32f), (regionAlpha << 24) | tint, gfx::BLEND_ADDITIVE);
        }
    }

    playerSprite.pos.x = ox + positionCenter.x;
    playerSprite.pos.y = oy + positionCenter.y;
    playerSprite.pos.z = fx(0.49f);
    g_AnmManager.Draw(&playerSprite);

    if (orbState != ORB_HIDDEN)
    {
        for (int i = 0; i < 2; i++)
        {
            orbsSprite[i].pos.x = ox + orbsPosition[i].x;
            orbsSprite[i].pos.y = oy + orbsPosition[i].y;
            orbsSprite[i].pos.z = fx(0.48f);
            g_AnmManager.Draw(&orbsSprite[i]);
        }
    }

    // The focus hitbox marker: EoSD shows it while focused.
    if (isFocus && IsAlive())
    {
        gfx::drawRect(ox + positionCenter.x - fx(2), oy + positionCenter.y - fx(2), ox + positionCenter.x + fx(2),
                      oy + positionCenter.y + fx(2), fx(0.47f), 0xFFFF4040, gfx::BLEND_ADDITIVE);
    }
}
