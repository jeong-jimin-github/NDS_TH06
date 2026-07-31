#include "bullet.h"

#include "anmidx.h"
#include "ascii.h"
#include "effect.h"
#include "gamestate.h"
#include "item.h"
#include "platform/sound.h"
#include "player.h"

#include <string.h>

BulletManager g_BulletManager;

// Per bullet type: the sprite script and the spawn-flash scripts, from
// BulletManager.cpp's g_BulletTypeInfos.
struct BulletTypeInfo
{
    u16 bullet;
    u16 spawnFast;
    u16 spawnNormal;
    u16 spawnSlow;
    u16 spawnDonut;
};

#define B3(n) (ANM_OFFSET_BULLET3 + (n))
#define B4(n) (ANM_OFFSET_BULLET4 + (n))

static const BulletTypeInfo kBulletTypes[10] = {
    /* PELLET    */ {B3(0), B3(14), B3(15), B3(16), B3(11)},
    /* RING_BALL */ {B3(1), B3(17), B3(18), B3(19), B3(12)},
    /* RICE      */ {B3(2), B3(17), B3(18), B3(19), B3(12)},
    /* BALL      */ {B3(3), B3(17), B3(18), B3(19), B3(12)},
    /* KUNAI     */ {B3(4), B3(17), B3(18), B3(19), B3(12)},
    /* SHARD     */ {B3(5), B3(17), B3(18), B3(19), B3(12)},
    /* BIG_BALL  */ {B3(6), B3(20), B3(20), B3(20), B3(13)},
    /* FIREBALL  */ {B3(7), B3(20), B3(20), B3(20), B3(13)},
    /* DAGGER    */ {B3(8), B3(20), B3(20), B3(20), B3(13)},
    /* BUBBLE    */ {B4(0), B4(2), B4(2), B4(2), B4(1)},
};

// Sprite-index shuffles that pick the flash size matching the bullet's colour.
static const u8 kSpriteOffset16Px[16] = {0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 0};
static const u8 kSpriteOffset32Px[8] = {0, 1, 1, 2, 2, 3, 4, 0};

void EnemyBulletShooter::Clear(void)
{
    memset(this, 0, sizeof(*this));
}
void EnemyLaserShooter::Clear(void)
{
    memset(this, 0, sizeof(*this));
}

bool BulletManager::Load(void)
{
    if (!g_AnmManager.LoadAnm(ANM_FILE_BULLET3, "etama3", ANM_OFFSET_BULLET3))
    {
        return false;
    }
    if (!g_AnmManager.LoadAnm(ANM_FILE_BULLET4, "etama4", ANM_OFFSET_BULLET4))
    {
        return false;
    }
    Reset();
    return true;
}

void BulletManager::Reset(void)
{
    memset(bullets, 0, sizeof(bullets));
    memset(lasers, 0, sizeof(lasers));
    nextBulletIndex = 0;
    liveCount = 0;
    time = 0;
}

// ----------------------------------------------------------------- spawn -----
bool BulletManager::SpawnSingleBullet(const EnemyBulletShooter *props, i32 idx1, i32 idx2, fx aimAngle)
{
    Bullet *b = NULL;
    for (int tries = 0; tries < BULLET_MAX; tries++)
    {
        Bullet *cand = &bullets[nextBulletIndex];
        nextBulletIndex++;
        if (nextBulletIndex >= BULLET_MAX)
        {
            nextBulletIndex = 0;
        }
        if (cand->state == BSTATE_FREE)
        {
            b = cand;
            break;
        }
    }
    if (!b)
    {
        return false;
    }

    fx angle = fx(0);
    fx speed = props->speed1;
    if (props->count2 > 0)
    {
        speed = props->speed1 - (props->speed1 - props->speed2) * fx(idx2) / fx(props->count2);
    }

    switch (props->aimMode)
    {
    case FAN_AIMED:
    case FAN:
        if (props->count1 & 1)
        {
            angle = fx((idx1 + 1) / 2) * props->angle2;
        }
        else
        {
            angle = fx(idx1 / 2) * props->angle2 + props->angle2 * fx(0.5f);
        }
        if (idx1 & 1)
        {
            angle = -angle;
        }
        if (props->aimMode == FAN_AIMED)
        {
            angle += aimAngle;
        }
        angle += props->angle1;
        break;

    case CIRCLE_AIMED:
        angle += aimAngle;
        // fall through
    case CIRCLE:
        if (props->count1 > 0)
        {
            angle += FX_2PI * fx(idx1) / fx(props->count1);
        }
        angle += fx(idx2) * props->angle2 + props->angle1;
        break;

    case OFFSET_CIRCLE_AIMED:
        angle += aimAngle;
        // fall through
    case OFFSET_CIRCLE:
        if (props->count1 > 0)
        {
            angle += FX_PI / fx(props->count1);
            angle += FX_2PI * fx(idx1) / fx(props->count1);
        }
        angle += props->angle1;
        break;

    case RANDOM_ANGLE:
        angle = g_Rng.GetRandomF32InRange(props->angle1 - props->angle2) + props->angle2;
        break;

    case RANDOM_SPEED:
        speed = g_Rng.GetRandomF32InRange(props->speed1 - props->speed2) + props->speed2;
        if (props->count1 > 0)
        {
            angle += FX_2PI * fx(idx1) / fx(props->count1);
        }
        angle += fx(idx2) * props->angle2 + props->angle1;
        break;

    case RANDOM:
        angle = g_Rng.GetRandomF32InRange(props->angle1 - props->angle2) + props->angle2;
        speed = g_Rng.GetRandomF32InRange(props->speed1 - props->speed2) + props->speed2;
        break;
    default:
        break;
    }

    int type = props->sprite;
    if (type < 0 || type >= 10)
    {
        type = 0;
    }

    b->state = BSTATE_ACTIVE;
    b->bulletType = (u8)type;
    b->speed = speed;
    b->angle = fxNormalizeAngle(angle);
    b->pos = props->position;
    b->pos.z = fx(0.1f);
    fx s, c;
    fxSinCos(b->angle, &s, &c);
    b->velocity = fxVec3(c * speed, s * speed, fx(0));
    b->exFlags = (u16)props->flags;
    b->spriteOffset = props->spriteOffset;
    b->timer = 0;
    b->isGrazed = 0;
    b->accel = fxVec3();
    b->dirChangeNumTimes = 0;
    b->dirChangeMaxTimes = 0;
    b->dirChangeInterval = 0;
    b->exInt0 = 0;
    b->exFloat0 = fx(0);
    b->exFloat1 = fx(0);

    // "ex" behaviours the ECL sets through flags.
    if (b->exFlags & 0x10)
    {
        b->accel = fxVec3(props->exFloats[0], props->exFloats[1], fx(0));
    }
    if (b->exFlags & 0x20)
    {
        b->exFloat0 = props->exFloats[0];
        b->exFloat1 = props->exFloats[1];
        b->exInt0 = props->exInts[0];
    }
    if (b->exFlags & 0x8)
    {
        b->dirChangeSpeed = props->exFloats[0];
        b->dirChangeRotation = props->exFloats[1];
        b->dirChangeInterval = props->exInts[0];
        b->dirChangeMaxTimes = (i16)props->exInts[1];
    }

    // The script selects the bullet *shape*; the colour is a shift of the active
    // sprite within that script, not a different script.
    g_AnmManager.SetAndExecuteScriptIdx(&b->vm, kBulletTypes[type].bullet);
    if (props->spriteOffset)
    {
        g_AnmManager.SetActiveSprite(&b->vm, b->vm.activeSpriteIndex + props->spriteOffset);
    }

    // Spawn flash: which variant depends on the shooter flags, and its sprite is
    // shifted so the flash matches the bullet's size/colour.
    u16 spawnScript = 0;
    if (b->exFlags & 2)
    {
        spawnScript = kBulletTypes[type].spawnFast;
    }
    else if (b->exFlags & 4)
    {
        spawnScript = kBulletTypes[type].spawnNormal;
    }
    else if (b->exFlags & 8)
    {
        spawnScript = kBulletTypes[type].spawnSlow;
    }
    else if (b->exFlags & 0x100)
    {
        spawnScript = kBulletTypes[type].spawnDonut;
    }

    if (spawnScript)
    {
        g_AnmManager.SetAndExecuteScriptIdx(&b->spawnVm, spawnScript);
        const AnmSprite *sp = b->vm.sprite;
        int extra = 0;
        if (sp)
        {
            int off = props->spriteOffset;
            if (sp->srcH <= 16)
            {
                extra = kSpriteOffset16Px[off & 15];
            }
            else if (sp->srcH <= 32)
            {
                extra = kSpriteOffset32Px[off & 7];
            }
            else
            {
                extra = off;
            }
        }
        if (extra)
        {
            g_AnmManager.SetActiveSprite(&b->spawnVm, b->spawnVm.activeSpriteIndex + extra);
        }
        b->spawnVm.pos = b->pos;
        b->state = BSTATE_SPAWNING;
    }
    return true;
}

bool BulletManager::SpawnBulletPattern(const EnemyBulletShooter *props)
{
    fx aim = g_Player.AngleToPlayer(&props->position);
    for (i32 i2 = 0; i2 < props->count2; i2++)
    {
        for (i32 i1 = 0; i1 < props->count1; i1++)
        {
            if (!SpawnSingleBullet(props, i1, i2, aim))
            {
                goto done;
            }
        }
    }
done:
    if (props->flags & 0x200)
    {
        snd::queue((SfxId)props->sfx);
    }
    else
    {
        snd::queue(SFX_ENEMY_SHOOT_0);
    }
    return true;
}

Laser *BulletManager::SpawnLaserPattern(const EnemyLaserShooter *props)
{
    for (int i = 0; i < LASER_MAX; i++)
    {
        Laser *l = &lasers[i];
        if (l->inUse)
        {
            continue;
        }
        memset(l, 0, sizeof(*l));
        l->inUse = 1;
        l->pos = props->position;
        l->angle = props->angle;
        l->speed = props->speed;
        l->startOffset = props->startOffset;
        l->endOffset = props->endOffset;
        l->startLength = props->startLength;
        l->width = props->width;
        l->startTime = props->startTime;
        l->duration = props->duration;
        l->endTime = props->stopTime;
        l->grazeDelay = props->grazeDelay;
        l->flags = (u16)props->flags;
        l->color = props->spriteOffset;
        l->timer = 0;
        l->state = 0;
        g_AnmManager.SetAndExecuteScriptIdx(&l->vm, ANM_OFFSET_BULLET3 + 9 + props->spriteOffset);
        return l;
    }
    return NULL;
}

// ---------------------------------------------------------------- update -----
void BulletManager::Update(void)
{
    time++;
    liveCount = 0;

    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (b->state == BSTATE_FREE)
        {
            continue;
        }

        if (b->state == BSTATE_SPAWNING)
        {
            // The flash plays out before the bullet starts moving.
            if (g_AnmManager.ExecuteScript(&b->spawnVm))
            {
                b->state = BSTATE_ACTIVE;
            }
            b->spawnVm.pos = b->pos;
            liveCount++;
            continue;
        }

        // ---- ex behaviours -------------------------------------------------
        if (b->exFlags & 0x10)
        {
            b->velocity.x += b->accel.x;
            b->velocity.y += b->accel.y;
        }
        if ((b->exFlags & 0x8) && b->dirChangeInterval > 0 && b->dirChangeNumTimes < b->dirChangeMaxTimes)
        {
            if ((b->timer % b->dirChangeInterval) == 0 && b->timer > 0)
            {
                b->dirChangeNumTimes++;
                b->angle = fxNormalizeAngle(b->angle + b->dirChangeRotation);
                b->speed = b->dirChangeSpeed;
                fx s, c;
                fxSinCos(b->angle, &s, &c);
                b->velocity = fxVec3(c * b->speed, s * b->speed, fx(0));
            }
        }
        if (b->exFlags & 0x20)
        {
            // Accelerate toward exFloat0 over exInt0 frames.
            if (b->timer < b->exInt0)
            {
                b->speed += (b->exFloat0 - b->speed) / fx(b->exInt0 - b->timer);
                fx s, c;
                fxSinCos(b->angle, &s, &c);
                b->velocity = fxVec3(c * b->speed, s * b->speed, fx(0));
            }
        }

        b->pos.x += b->velocity.x;
        b->pos.y += b->velocity.y;

        // ---- collision -----------------------------------------------------
        const AnmSprite *sp = b->vm.sprite;
        fx w = sp ? fx(sp->srcW) : fx(8);
        fx h = sp ? fx(sp->srcH) : fx(8);
        // EoSD's hitbox is noticeably smaller than the sprite.
        fxVec3 hitSize(w * fx(0.5f), h * fx(0.5f), fx(0));

        if (!b->isGrazed)
        {
            int grazed = g_Player.CheckGraze(&b->pos, &hitSize);
            if (grazed == 1)
            {
                b->isGrazed = 1;
            }
            else if (grazed == 2)
            {
                b->state = BSTATE_FREE;
                g_ItemManager.SpawnItem(&b->pos, ITEM_POINT_BULLET, 0);
                continue;
            }
        }
        if (g_Player.CalcKillBoxCollision(&b->pos, &hitSize) == 2)
        {
            b->state = BSTATE_FREE;
            g_ItemManager.SpawnItem(&b->pos, ITEM_POINT_BULLET, 0);
            continue;
        }

        // ---- despawn -------------------------------------------------------
        if (!g_GameState.IsInBounds(b->pos.x, b->pos.y, w + fx(64), h + fx(64)))
        {
            b->state = BSTATE_FREE;
            continue;
        }

        g_AnmManager.ExecuteScript(&b->vm);
        b->vm.pos = b->pos;
        // Kunai/rice/dagger point along their travel direction.
        if (b->bulletType == 2 || b->bulletType == 4 || b->bulletType == 5 || b->bulletType == 8)
        {
            b->vm.rotation.z = b->angle;
        }
        b->timer++;
        liveCount++;
    }

    // ---- lasers -----------------------------------------------------------
    for (int i = 0; i < LASER_MAX; i++)
    {
        Laser *l = &lasers[i];
        if (!l->inUse)
        {
            continue;
        }
        l->timer++;
        if (l->timer < l->startTime)
        {
            continue;
        }
        if (l->endTime > 0 && l->timer > l->endTime)
        {
            l->inUse = 0;
            continue;
        }
        l->startOffset += l->speed;
        l->endOffset += l->speed;

        // Laser hit test: an axis-aligned box in the laser's own frame.
        fx len = l->endOffset - l->startOffset;
        if (len < fx(0))
        {
            len = fx(0);
        }
        fx s, c;
        fxSinCos(l->angle, &s, &c);
        fx midDist = l->startOffset + len / fx(2);
        fxVec3 mid(l->pos.x + c * midDist, l->pos.y + s * midDist, fx(0));
        fxVec3 size(len, l->width, fx(0));
        if (l->timer > l->grazeDelay)
        {
            g_Player.CheckGraze(&mid, &size);
            g_Player.CalcKillBoxCollision(&mid, &size);
        }
        g_AnmManager.ExecuteScript(&l->vm);
    }
}

// ---------------------------------------------------------------- removal ----
void BulletManager::RemoveAllBullets(bool turnIntoItem)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (b->state == BSTATE_FREE)
        {
            continue;
        }
        if (turnIntoItem)
        {
            g_ItemManager.SpawnItem(&b->pos, ITEM_POINT_BULLET, 0);
        }
        b->state = BSTATE_FREE;
    }
    for (int i = 0; i < LASER_MAX; i++)
    {
        lasers[i].inUse = 0;
    }
    liveCount = 0;
}

void BulletManager::TurnAllBulletsIntoPoints(void)
{
    RemoveAllBullets(true);
}

i32 BulletManager::DespawnBullets(i32 maxBonusScore, bool awardPoints)
{
    i32 count = 0;
    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (b->state == BSTATE_FREE)
        {
            continue;
        }
        if (awardPoints)
        {
            i32 bonus = maxBonusScore;
            g_GameState.AddScore((u32)bonus);
            g_Ascii.CreatePopup(&b->pos, bonus, 0xFFFFFF80);
        }
        b->state = BSTATE_FREE;
        count++;
    }
    liveCount = 0;
    return count;
}

// ------------------------------------------------------------------ draw -----
void BulletManager::Draw(void)
{
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);

    for (int i = 0; i < LASER_MAX; i++)
    {
        Laser *l = &lasers[i];
        if (!l->inUse || l->timer < l->startTime)
        {
            continue;
        }
        fx len = l->endOffset - l->startOffset;
        if (len <= fx(0))
        {
            continue;
        }
        fx s, c;
        fxSinCos(l->angle, &s, &c);
        fx midDist = l->startOffset + len / fx(2);
        l->vm.pos.x = ox + l->pos.x + c * midDist;
        l->vm.pos.y = oy + l->pos.y + s * midDist;
        l->vm.pos.z = fx(0.11f);
        l->vm.rotation.z = l->angle;
        const AnmSprite *sp = l->vm.sprite;
        if (sp && sp->srcW > 0)
        {
            l->vm.scaleX = len / fx(sp->srcW);
            l->vm.scaleY = l->width / fx(sp->srcH);
        }
        g_AnmManager.Draw(&l->vm);
    }

    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (b->state == BSTATE_FREE)
        {
            continue;
        }
        if (b->state == BSTATE_SPAWNING)
        {
            b->spawnVm.pos.x = ox + b->pos.x;
            b->spawnVm.pos.y = oy + b->pos.y;
            b->spawnVm.pos.z = fx(0.1f);
            g_AnmManager.Draw(&b->spawnVm);
            continue;
        }
        b->vm.pos.x = ox + b->pos.x;
        b->vm.pos.y = oy + b->pos.y;
        b->vm.pos.z = fx(0.1f);
        g_AnmManager.Draw(&b->vm);
    }
}
