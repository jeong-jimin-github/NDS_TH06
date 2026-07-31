#include "enemy.h"

#include "anmidx.h"
#include "ascii.h"
#include "effect.h"
#include "gamestate.h"
#include "gui.h"
#include "item.h"
#include "msgvm.h"
#include "platform/sound.h"
#include "player.h"
#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

EnemyManager g_EnemyManager;

// ------------------------------------------------------------- ECL opcodes ---
enum EclOpcode
{
    OP_NOP = 0,
    OP_UNIMP,
    OP_JUMP,
    OP_JUMPDEC,
    OP_SETINT,
    OP_SETFLOAT,
    OP_SETINTRAND,
    OP_SETINTRANDMIN,
    OP_SETFLOATRAND,
    OP_SETFLOATRANDMIN,
    OP_SETVARSELFX,
    OP_SETVARSELFY,
    OP_SETVARSELFZ,
    OP_MATHINTADD,
    OP_MATHINTSUB,
    OP_MATHINTMUL,
    OP_MATHINTDIV,
    OP_MATHINTMOD,
    OP_MATHINC,
    OP_MATHDEC,
    OP_MATHFLOATADD,
    OP_MATHFLOATSUB,
    OP_MATHFLOATMUL,
    OP_MATHFLOATDIV,
    OP_MATHFLOATMOD,
    OP_MATHATAN2,
    OP_MATHNORMANGLE,
    OP_CMPINT,
    OP_CMPFLOAT,
    OP_JUMPLSS,
    OP_JUMPLEQ,
    OP_JUMPEQU,
    OP_JUMPGRE,
    OP_JUMPGEQ,
    OP_JUMPNEQ,
    OP_CALL,
    OP_RET,
    OP_CALLLSS,
    OP_CALLLEQ,
    OP_CALLEQU,
    OP_CALLGRE,
    OP_CALLGEQ,
    OP_CALLNEQ,
    OP_MOVEPOSITION,
    OP_MOVEAXISVELOCITY,
    OP_MOVEVELOCITY,
    OP_MOVEANGULARVELOCITY,
    OP_MOVESPEED,
    OP_MOVEACCELERATION,
    OP_MOVERAND,
    OP_MOVERANDINBOUND,
    OP_MOVEATPLAYER,
    OP_MOVEDIRTIMEDECELERATE,
    OP_MOVEDIRTIMEDECELERATEFAST,
    OP_MOVEDIRTIMEACCELERATE,
    OP_MOVEDIRTIMEACCELERATEFAST,
    OP_MOVEPOSITIONTIMELINEAR,
    OP_MOVEPOSITIONTIMEDECELERATE,
    OP_MOVEPOSITIONTIMEDECELERATEFAST,
    OP_MOVEPOSITIONTIMEACCELERATE,
    OP_MOVEPOSITIONTIMEACCELERATEFAST,
    OP_MOVETIMEDECELERATE,
    OP_MOVETIMEDECELERATEFAST,
    OP_MOVETIMEACCELERATE,
    OP_MOVETIMEACCELERATEFAST,
    OP_MOVEBOUNDSSET,
    OP_MOVEBOUNDSDISABLE,
    OP_BULLETFANAIMED,
    OP_BULLETFAN,
    OP_BULLETCIRCLEAIMED,
    OP_BULLETCIRCLE,
    OP_BULLETOFFSETCIRCLEAIMED,
    OP_BULLETOFFSETCIRCLE,
    OP_BULLETRANDOMANGLE,
    OP_BULLETRANDOMSPEED,
    OP_BULLETRANDOM,
    OP_SHOOTINTERVAL,
    OP_SHOOTINTERVALDELAYED,
    OP_SHOOTDISABLED,
    OP_SHOOTENABLED,
    OP_SHOOTNOW,
    OP_SHOOTOFFSET,
    OP_BULLETEFFECTS,
    OP_BULLETCANCEL,
    OP_BULLETSOUND,
    OP_LASERCREATE,
    OP_LASERCREATEAIMED,
    OP_LASERINDEX,
    OP_LASERROTATE,
    OP_LASERROTATEFROMPLAYER,
    OP_LASEROFFSET,
    OP_LASERTEST,
    OP_LASERCANCEL,
    OP_SPELLCARDSTART,
    OP_SPELLCARDEND,
    OP_ENEMYCREATE,
    OP_ENEMYKILLALL,
    OP_ANMSETMAIN,
    OP_ANMSETPOSES,
    OP_ANMSETSLOT,
    OP_ANMSETDEATH,
    OP_BOSSSET,
    OP_SPELLCARDEFFECT,
    OP_ENEMYSETHITBOX,
    OP_ENEMYFLAGCOLLISION,
    OP_ENEMYFLAGCANTAKEDAMAGE,
    OP_EFFECTSOUND,
    OP_ENEMYFLAGDEATH,
    OP_DEATHCALLBACKSUB,
    OP_ENEMYINTERRUPTSET,
    OP_ENEMYINTERRUPT,
    OP_ENEMYLIFESET,
    OP_BOSSTIMERSET,
    OP_LIFECALLBACKTHRESHOLD,
    OP_LIFECALLBACKSUB,
    OP_TIMERCALLBACKTHRESHOLD,
    OP_TIMERCALLBACKSUB,
    OP_ENEMYFLAGINTERACTABLE,
    OP_EFFECTPARTICLE,
    OP_DROPITEMS,
    OP_ANMFLAGROTATION,
    OP_EXINSCALL,
    OP_EXINSREPEAT,
    OP_TIMESET,
    OP_DROPITEMID,
    OP_STDUNPAUSE,
    OP_BOSSSETLIFECOUNT,
    OP_DEBUGWATCH,
    OP_ANMINTERRUPTMAIN,
    OP_ANMINTERRUPTSLOT,
    OP_ENEMYFLAGDISABLECALLSTACK,
    OP_BULLETRANKINFLUENCE,
    OP_ENEMYFLAGINVISIBLE,
    OP_BOSSTIMERCLEAR,
    OP_LASERCLEARALL,
    OP_SPELLCARDFLAGTIMEOUT,
};

// The drop table EoSD walks for enemies whose spawn left the item id at -1
// (EnemyManager.cpp's g_RandomItems).
static const u8 kRandomItems[32] = {
    ITEM_POWER_SMALL, ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POWER_SMALL,
    ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POINT,       ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POWER_SMALL,
    ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POWER_SMALL,
    ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POWER_SMALL,
    ITEM_POINT,       ITEM_POWER_SMALL, ITEM_POWER_SMALL, ITEM_POINT,       ITEM_POINT,       ITEM_POINT,
    ITEM_POWER_SMALL, ITEM_POWER_BIG};

// ------------------------------------------------------- variable access -----
#define ECL_VAR_MIN (-10025)
#define ECL_VAR_MAX (-10001)

static inline bool isVar(i32 v)
{
    return v <= ECL_VAR_MAX && v >= ECL_VAR_MIN;
}

static i32 readI32(const void *p)
{
    i32 v;
    memcpy(&v, p, 4);
    return v;
}
static u32 readU32(const void *p)
{
    u32 v;
    memcpy(&v, p, 4);
    return v;
}
static i16 readI16(const void *p)
{
    i16 v;
    memcpy(&v, p, 2);
    return v;
}

static fx varFloat(const Enemy *e, i32 id);

static i32 varInt(const Enemy *e, i32 id)
{
    switch (id)
    {
    case -10001:
        return e->ctx.vars[0];
    case -10002:
        return e->ctx.vars[1];
    case -10003:
        return e->ctx.vars[2];
    case -10004:
        return e->ctx.vars[3];
    case -10009:
        return e->ctx.vars[4];
    case -10010:
        return e->ctx.vars[5];
    case -10011:
        return e->ctx.vars[6];
    case -10012:
        return e->ctx.vars[7];
    case -10013:
        return (i32)g_GameState.difficulty;
    case -10014:
        return g_GameState.rank;
    case -10022:
        return e->ctx.time;
    case -10024:
        return e->life;
    case -10025:
        return GameState::CharacterShotType();
    default:
        // Float-typed sources read as their truncated integer value.
        return varFloat(e, id).toInt();
    }
}

static fx varFloat(const Enemy *e, i32 id)
{
    switch (id)
    {
    case -10005:
        return e->ctx.floats[0];
    case -10006:
        return e->ctx.floats[1];
    case -10007:
        return e->ctx.floats[2];
    case -10008:
        return e->ctx.floats[3];
    case -10015:
        return e->position.x;
    case -10016:
        return e->position.y;
    case -10017:
        return e->position.z;
    case -10018:
        return g_Player.positionCenter.x;
    case -10019:
        return g_Player.positionCenter.y;
    case -10020:
        return g_Player.positionCenter.z;
    case -10021:
        return g_Player.AngleToPlayer(&e->position);
    case -10023:
    {
        fx dx = g_Player.positionCenter.x - e->position.x;
        fx dy = g_Player.positionCenter.y - e->position.y;
        return fxSqrt(dx * dx + dy * dy);
    }
    default:
        return fx(varInt(e, id));
    }
}

static void setVarInt(Enemy *e, i32 id, i32 v)
{
    switch (id)
    {
    case -10001:
        e->ctx.vars[0] = v;
        break;
    case -10002:
        e->ctx.vars[1] = v;
        break;
    case -10003:
        e->ctx.vars[2] = v;
        break;
    case -10004:
        e->ctx.vars[3] = v;
        break;
    case -10009:
        e->ctx.vars[4] = v;
        break;
    case -10010:
        e->ctx.vars[5] = v;
        break;
    case -10011:
        e->ctx.vars[6] = v;
        break;
    case -10012:
        e->ctx.vars[7] = v;
        break;
    case -10022:
        e->ctx.time = v;
        break;
    case -10024:
        e->life = v;
        break;
    default:
        break;
    }
}

static void setVarFloat(Enemy *e, i32 id, fx v)
{
    switch (id)
    {
    case -10005:
        e->ctx.floats[0] = v;
        break;
    case -10006:
        e->ctx.floats[1] = v;
        break;
    case -10007:
        e->ctx.floats[2] = v;
        break;
    case -10008:
        e->ctx.floats[3] = v;
        break;
    case -10015:
        e->position.x = v;
        break;
    case -10016:
        e->position.y = v;
        break;
    case -10017:
        e->position.z = v;
        break;
    default:
        setVarInt(e, id, v.toInt());
        break;
    }
}

// Argument readers: an argument is either a literal or a variable reference.
static i32 argInt(const Enemy *e, const void *p)
{
    i32 raw = readI32(p);
    return isVar(raw) ? varInt(e, raw) : raw;
}

static fx argFloat(const Enemy *e, const void *p)
{
    i32 raw = readI32(p);
    if (isVar(raw))
    {
        return varFloat(e, raw);
    }
    return fxFromIeee((u32)raw);
}

// ----------------------------------------------------------- enemy helpers ---
i32 Enemy::BulletRankAmount1(i32 scale) const
{
    return scale * (bulletRankAmount1High - bulletRankAmount1Low) / 32 + bulletRankAmount1Low;
}
i32 Enemy::BulletRankAmount2(i32 scale) const
{
    return scale * (bulletRankAmount2High - bulletRankAmount2Low) / 32 + bulletRankAmount2Low;
}
fx Enemy::BulletRankSpeed(fx scale) const
{
    return scale * (bulletRankSpeedHigh - bulletRankSpeedLow) / fx(32) + bulletRankSpeedLow;
}
i32 Enemy::ShootIntervalScaled(i32 scale) const
{
    i32 lo = shootInterval / 5;
    return scale * (-lo - lo) / 32 + lo;
}

void Enemy::ClampPos(void)
{
    if (!moveLimitEnabled)
    {
        return;
    }
    if (position.x < lowerMoveLimit.x)
    {
        position.x = lowerMoveLimit.x;
        axisSpeed.x = fx(0);
    }
    if (position.x > upperMoveLimit.x)
    {
        position.x = upperMoveLimit.x;
        axisSpeed.x = fx(0);
    }
    if (position.y < lowerMoveLimit.y)
    {
        position.y = lowerMoveLimit.y;
        axisSpeed.y = fx(0);
    }
    if (position.y > upperMoveLimit.y)
    {
        position.y = upperMoveLimit.y;
        axisSpeed.y = fx(0);
    }
}

void Enemy::Move(void)
{
    if (moveInterpTime > 0)
    {
        moveInterpTimer++;
        fx t = fx(moveInterpTimer) / fx(moveInterpTime);
        if (t > fx(1))
        {
            t = fx(1);
        }
        // Easing shapes, matching the ANM pos-time modes.
        u8 mode = moveInterpMode & 7;
        if (mode == 1)
        {
            fx u = fx(1) - t;
            t = fx(1) - u * u;
        }
        else if (mode == 2)
        {
            t = t * t;
        }
        else if (mode == 3)
        {
            fx u = fx(1) - t;
            u = u * u;
            t = fx(1) - u * u;
        }
        else if (mode == 4)
        {
            fx u = t * t;
            t = u * u;
        }

        if (moveInterpMode & 8)
        {
            // Interpolating speed/angle rather than position.
            speed = moveSpeedStart + (moveSpeedEnd - moveSpeedStart) * t;
            angle = moveAngleStart + (moveAngleEnd - moveAngleStart) * t;
            fx s, c;
            fxSinCos(angle, &s, &c);
            axisSpeed = fxVec3(c * speed, s * speed, fx(0));
        }
        else
        {
            position.x = moveInterpStart.x + (moveInterpEnd.x - moveInterpStart.x) * t;
            position.y = moveInterpStart.y + (moveInterpEnd.y - moveInterpStart.y) * t;
        }
        if (moveInterpTimer >= moveInterpTime)
        {
            moveInterpTime = 0;
            if (!(moveInterpMode & 8))
            {
                axisSpeed = fxVec3();
            }
        }
        if (!(moveInterpMode & 8))
        {
            ClampPos();
            return;
        }
    }

    if (angularVelocity.v != 0)
    {
        angle = fxNormalizeAngle(angle + angularVelocity);
        fx s, c;
        fxSinCos(angle, &s, &c);
        axisSpeed = fxVec3(c * speed, s * speed, fx(0));
    }
    if (acceleration.v != 0)
    {
        speed += acceleration;
        fx s, c;
        fxSinCos(angle, &s, &c);
        axisSpeed = fxVec3(c * speed, s * speed, fx(0));
    }

    position.x += axisSpeed.x;
    position.y += axisSpeed.y;
    ClampPos();
}

void Enemy::Despawn(void)
{
    flags.active = 0;
    for (int i = 0; i < ENEMY_LASER_SLOTS; i++)
    {
        lasers[i] = NULL;
    }
}

bool Enemy::HandleLifeCallback(void)
{
    if (lifeCallbackSub >= 0 && life <= lifeCallbackThreshold)
    {
        lifeCallbackThreshold = -1;
        i32 sub = lifeCallbackSub;
        lifeCallbackSub = -1;
        g_EnemyManager.CallEclSub(&ctx, (i16)sub);
        return true;
    }
    return false;
}

bool Enemy::HandleTimerCallback(void)
{
    if (timerCallbackSub >= 0 && bossTimer >= timerCallbackThreshold && timerCallbackThreshold > 0)
    {
        timerCallbackThreshold = -1;
        i32 sub = timerCallbackSub;
        timerCallbackSub = -1;
        g_EnemyManager.CallEclSub(&ctx, (i16)sub);
        return true;
    }
    return false;
}

// -------------------------------------------------------------- manager ------
static void *readWholeFile(const char *path)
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
    if (buf && fread(buf, 1, size, f) != (size_t)size)
    {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}

bool EnemyManager::LoadStage(int stage)
{
    Reset();
    if (eclBlob)
    {
        free(eclBlob);
        eclBlob = NULL;
    }
    if (subTable)
    {
        free(subTable);
        subTable = NULL;
    }

    char path[64];
    snprintf(path, sizeof(path), "nitro:/ecl/ecldata%d.ecl", stage);
    eclBlob = readWholeFile(path);
    if (!eclBlob)
    {
        return false;
    }
    eclHeader = (const EclRawHeader *)eclBlob;
    int n = eclHeader->subCount;
    if (n <= 0 || n > 4096)
    {
        return false;
    }
    subTable = (const EclRawInstr **)malloc(sizeof(void *) * n);
    if (!subTable)
    {
        return false;
    }
    for (int i = 0; i < n; i++)
    {
        subTable[i] = (const EclRawInstr *)((const u8 *)eclBlob + eclHeader->subOffsets[i]);
    }
    timeline = (const EclTimelineInstr *)((const u8 *)eclBlob + eclHeader->timelineOffsets[0]);
    timelineInstr = timeline;
    timelineTime = 0;

    // Enemy sprite sheets for this stage.
    char name[24];
    snprintf(name, sizeof(name), "stg%denm", stage);
    g_AnmManager.LoadAnm(ANM_FILE_ENEMY, name, ANM_OFFSET_ENEMY);
    snprintf(name, sizeof(name), "stg%denm2", stage);
    // Not every stage has a second sheet; a failure here is not fatal.
    g_AnmManager.LoadAnm(ANM_FILE_ENEMY2, name, ANM_OFFSET_ENEMY);
    return true;
}

void EnemyManager::Reset(void)
{
    memset(enemies, 0, sizeof(enemies));
    memset(bosses, 0, sizeof(bosses));
    liveCount = 0;
    timelineInstr = timeline;
    timelineTime = 0;
    spellcardActive = false;
    spellcardCapturing = false;
    spellcardUsedBomb = false;
    spellcardId = -1;
    spellcardScore = 0;
    randomItemSpawnIndex = g_Rng.GetRandomU16InRange(3);
    randomItemTableIndex = g_Rng.GetRandomU16InRange(8);
}

bool EnemyManager::CallEclSub(EclContext *ctx, i16 subId) const
{
    if (!subTable || subId < 0 || subId >= eclHeader->subCount)
    {
        return false;
    }
    ctx->currentInstr = subTable[subId];
    ctx->time = 0;
    ctx->subId = subId;
    return true;
}

Enemy *EnemyManager::SpawnEnemy(i32 eclSubId, const fxVec3 *pos, i16 life, i16 itemDrop, i32 score)
{
    for (int i = 0; i < ENEMY_MAX; i++)
    {
        Enemy *e = &enemies[i];
        if (e->flags.active)
        {
            continue;
        }
        memset(e, 0, sizeof(*e));
        e->flags.active = 1;
        e->flags.interactable = 1;
        e->position = *pos;
        e->life = life;
        e->maxLife = life > 0 ? life : 1;
        e->itemDrop = (i8)itemDrop;
        e->score = score;
        e->hitboxSize = fxVec3(fx(16), fx(16), fx(0));
        e->color = 0xFFFFFFFF;
        e->stackDepth = 0;
        e->shootInterval = 0;
        e->shootEnabled = true;
        e->deathCallbackSub = -1;
        e->lifeCallbackSub = -1;
        e->timerCallbackSub = -1;
        e->lifeCallbackThreshold = -1;
        e->timerCallbackThreshold = -1;
        e->deathAnm1 = e->deathAnm2 = e->deathAnm3 = 0;
        for (int k = 0; k < 8; k++)
        {
            e->interrupts[k] = -1;
        }
        e->bulletProps.Clear();
        e->laserProps.Clear();
        if (!CallEclSub(&e->ctx, (i16)eclSubId))
        {
            e->flags.active = 0;
            return NULL;
        }
        return e;
    }
    return NULL;
}

// ------------------------------------------------------------- timeline ------
void EnemyManager::RunTimeline(void)
{
    if (!timelineInstr)
    {
        return;
    }
    // Opcodes 0-7 are all enemy spawns; the low bits select "with stats" versus
    // "life -1 / no item", and 4-7 additionally randomise any coordinate set to
    // -999.  8 shows a dialogue, 9 waits for it, 11 sets power, 12 waits for a
    // boss.  Instructions only fire on their exact frame.
    while (timelineInstr->time >= 0)
    {
        if (timelineTime < timelineInstr->time)
        {
            break;
        }
        if (timelineTime == timelineInstr->time)
        {
            const u8 *a = timelineInstr->args;
            int op = timelineInstr->opCode;
            if (op <= 7)
            {
                if (!g_Gui.bossPresent)
                {
                    fxVec3 pos(fxFromIeee(readU32(a)), fxFromIeee(readU32(a + 4)), fxFromIeee(readU32(a + 8)));
                    if (op >= 4)
                    {
                        if (pos.x <= fx(-990))
                        {
                            pos.x = g_Rng.GetRandomF32InRange(fx(GAME_REGION_WIDTH));
                        }
                        if (pos.y <= fx(-990))
                        {
                            pos.y = g_Rng.GetRandomF32InRange(fx(GAME_REGION_HEIGHT));
                        }
                        if (pos.z <= fx(-990))
                        {
                            pos.z = g_Rng.GetRandomF32InRange(fx(800));
                        }
                    }
                    if (op & 1)
                    {
                        SpawnEnemy(timelineInstr->arg0, &pos, -1, (i16)ITEM_NONE, -1);
                    }
                    else
                    {
                        SpawnEnemy(timelineInstr->arg0, &pos, readI16(a + 12), readI16(a + 14), readI32(a + 16));
                    }
                }
            }
            else if (op == 8)
            {
                // Each conversation exists once per playable character.
                g_Msg.Start(timelineInstr->arg0 + g_GameState.character * 10);
            }
            else if (op == 9)
            {
                // Hold the timeline until the conversation finishes.
                if (g_Msg.Active())
                {
                    return;
                }
            }
            else if (op == 11)
            {
                g_GameState.currentPower = (u16)timelineInstr->arg0;
                g_Gui.MarkPowerDirty();
            }
            else if (op == 12)
            {
                // Hold the timeline while the named boss is still alive.
                int b = timelineInstr->arg0 & 7;
                if (bosses[b] && bosses[b]->flags.active)
                {
                    return;
                }
            }
        }
        timelineInstr = (const EclTimelineInstr *)((const u8 *)timelineInstr + timelineInstr->size);
    }
    timelineTime++;
}

// ------------------------------------------------------------- the ECL VM ----
bool EnemyManager::RunEcl(Enemy *e)
{
    if (!e->ctx.currentInstr)
    {
        return true;
    }

    int guard = 0;
    while (e->ctx.currentInstr)
    {
        if (++guard > 4096)
        {
            break; // runaway script, drop out for this frame
        }
        const EclRawInstr *ins = e->ctx.currentInstr;
        const u8 *a = ins->args;

        // Instructions fire on their exact frame; anything already in the past
        // is stepped over without running.
        if (ins->time > e->ctx.time)
        {
            break;
        }
        if (ins->time < e->ctx.time)
        {
            e->ctx.currentInstr = eclNext(ins);
            continue;
        }

        // The field name reads like a skip mask, but the decompilation runs an
        // instruction only when the bit for the current difficulty is *set*.
        if (!(ins->skipForDifficulty & (1 << (int)g_GameState.difficulty)))
        {
            e->ctx.currentInstr = eclNext(ins);
            continue;
        }

        bool advanced = false;
        switch (ins->opCode)
        {
        case OP_UNIMP:
            // Terminates the enemy, and is what pads the end of a sub list.
            e->ctx.currentInstr = NULL;
            return true;

        case OP_NOP:
        case OP_DEBUGWATCH:
            break;

        // ---- control flow --------------------------------------------------
        case OP_JUMP:
            e->ctx.currentInstr = (const EclRawInstr *)((const u8 *)subTable[e->ctx.subId] + readI32(a + 4));
            e->ctx.time = readI32(a);
            advanced = true;
            break;

        case OP_JUMPDEC:
        {
            i32 varId = readI32(a + 8);
            i32 v = varInt(e, varId) - 1;
            setVarInt(e, varId, v);
            if (v > 0)
            {
                e->ctx.currentInstr = (const EclRawInstr *)((const u8 *)subTable[e->ctx.subId] + readI32(a + 4));
                e->ctx.time = readI32(a);
                advanced = true;
            }
            break;
        }

        case OP_JUMPLSS:
        case OP_JUMPLEQ:
        case OP_JUMPEQU:
        case OP_JUMPGRE:
        case OP_JUMPGEQ:
        case OP_JUMPNEQ:
        {
            i32 c = e->ctx.compareRegister;
            bool take = false;
            switch (ins->opCode)
            {
            case OP_JUMPLSS:
                take = c < 0;
                break;
            case OP_JUMPLEQ:
                take = c <= 0;
                break;
            case OP_JUMPEQU:
                take = c == 0;
                break;
            case OP_JUMPGRE:
                take = c > 0;
                break;
            case OP_JUMPGEQ:
                take = c >= 0;
                break;
            default:
                take = c != 0;
                break;
            }
            if (take)
            {
                e->ctx.currentInstr = (const EclRawInstr *)((const u8 *)subTable[e->ctx.subId] + readI32(a + 4));
                e->ctx.time = readI32(a);
                advanced = true;
            }
            break;
        }

        case OP_CALL:
        case OP_CALLLSS:
        case OP_CALLLEQ:
        case OP_CALLEQU:
        case OP_CALLGRE:
        case OP_CALLGEQ:
        case OP_CALLNEQ:
        {
            bool take = true;
            if (ins->opCode != OP_CALL)
            {
                i32 lhs = argInt(e, a + 12);
                i32 rhs = readI32(a + 16);
                i32 c = lhs < rhs ? -1 : (lhs > rhs ? 1 : 0);
                switch (ins->opCode)
                {
                case OP_CALLLSS:
                    take = c < 0;
                    break;
                case OP_CALLLEQ:
                    take = c <= 0;
                    break;
                case OP_CALLEQU:
                    take = c == 0;
                    break;
                case OP_CALLGRE:
                    take = c > 0;
                    break;
                case OP_CALLGEQ:
                    take = c >= 0;
                    break;
                default:
                    take = c != 0;
                    break;
                }
            }
            if (take && e->stackDepth < ECL_STACK_DEPTH)
            {
                // Return address is the instruction after the call.
                EclContext saved = e->ctx;
                saved.currentInstr = eclNext(ins);
                e->stack[e->stackDepth++] = saved;
                i32 sub = readI32(a);
                i32 v0 = readI32(a + 4);
                u32 f0 = readU32(a + 8);
                CallEclSub(&e->ctx, (i16)sub);
                e->ctx.vars[0] = v0;
                e->ctx.floats[0] = fxFromIeee(f0);
                advanced = true;
            }
            break;
        }

        case OP_RET:
            if (e->stackDepth > 0)
            {
                e->ctx = e->stack[--e->stackDepth];
                advanced = true;
            }
            else
            {
                e->ctx.currentInstr = NULL;
                return true;
            }
            break;

        // ---- variables and arithmetic --------------------------------------
        case OP_SETINT:
            setVarInt(e, readI32(a), argInt(e, a + 4));
            break;
        case OP_SETFLOAT:
            setVarFloat(e, readI32(a), argFloat(e, a + 4));
            break;
        case OP_SETINTRAND:
            setVarInt(e, readI32(a), (i32)g_Rng.GetRandomU16InRange((u16)argInt(e, a + 4)));
            break;
        case OP_SETINTRANDMIN:
            setVarInt(e, readI32(a),
                      (i32)g_Rng.GetRandomU16InRange((u16)argInt(e, a + 4)) + argInt(e, a + 8));
            break;
        case OP_SETFLOATRAND:
            setVarFloat(e, readI32(a), g_Rng.GetRandomF32InRange(argFloat(e, a + 4)));
            break;
        case OP_SETFLOATRANDMIN:
            setVarFloat(e, readI32(a), g_Rng.GetRandomF32InRange(argFloat(e, a + 4)) + argFloat(e, a + 8));
            break;
        case OP_SETVARSELFX:
            setVarFloat(e, readI32(a), e->position.x);
            break;
        case OP_SETVARSELFY:
            setVarFloat(e, readI32(a), e->position.y);
            break;
        case OP_SETVARSELFZ:
            setVarFloat(e, readI32(a), e->position.z);
            break;

        case OP_MATHINTADD:
            setVarInt(e, readI32(a), argInt(e, a + 4) + argInt(e, a + 8));
            break;
        case OP_MATHINTSUB:
            setVarInt(e, readI32(a), argInt(e, a + 4) - argInt(e, a + 8));
            break;
        case OP_MATHINTMUL:
            setVarInt(e, readI32(a), argInt(e, a + 4) * argInt(e, a + 8));
            break;
        case OP_MATHINTDIV:
        {
            i32 d = argInt(e, a + 8);
            setVarInt(e, readI32(a), d ? argInt(e, a + 4) / d : 0);
            break;
        }
        case OP_MATHINTMOD:
        {
            i32 d = argInt(e, a + 8);
            setVarInt(e, readI32(a), d ? argInt(e, a + 4) % d : 0);
            break;
        }
        case OP_MATHINC:
            setVarInt(e, readI32(a), argInt(e, a) + 1);
            break;
        case OP_MATHDEC:
            setVarInt(e, readI32(a), argInt(e, a) - 1);
            break;
        case OP_MATHFLOATADD:
            setVarFloat(e, readI32(a), argFloat(e, a + 4) + argFloat(e, a + 8));
            break;
        case OP_MATHFLOATSUB:
            setVarFloat(e, readI32(a), argFloat(e, a + 4) - argFloat(e, a + 8));
            break;
        case OP_MATHFLOATMUL:
            setVarFloat(e, readI32(a), argFloat(e, a + 4) * argFloat(e, a + 8));
            break;
        case OP_MATHFLOATDIV:
        {
            fx d = argFloat(e, a + 8);
            setVarFloat(e, readI32(a), d.v ? argFloat(e, a + 4) / d : fx(0));
            break;
        }
        case OP_MATHFLOATMOD:
        {
            fx d = argFloat(e, a + 8);
            fx n = argFloat(e, a + 4);
            if (d.v)
            {
                n.v = n.v % d.v;
            }
            setVarFloat(e, readI32(a), n);
            break;
        }
        case OP_MATHATAN2:
            setVarFloat(e, readI32(a), fxAtan2(argFloat(e, a + 8), argFloat(e, a + 4)));
            break;
        case OP_MATHNORMANGLE:
            setVarFloat(e, readI32(a), fxNormalizeAngle(argFloat(e, a)));
            break;

        case OP_CMPINT:
        {
            i32 l = argInt(e, a), r = argInt(e, a + 4);
            e->ctx.compareRegister = l < r ? -1 : (l > r ? 1 : 0);
            break;
        }
        case OP_CMPFLOAT:
        {
            fx l = argFloat(e, a), r = argFloat(e, a + 4);
            e->ctx.compareRegister = l < r ? -1 : (l > r ? 1 : 0);
            break;
        }

        // ---- movement ------------------------------------------------------
        case OP_MOVEPOSITION:
            e->position = fxVec3(argFloat(e, a), argFloat(e, a + 4), argFloat(e, a + 8));
            break;
        case OP_MOVEAXISVELOCITY:
            e->axisSpeed = fxVec3(argFloat(e, a), argFloat(e, a + 4), argFloat(e, a + 8));
            break;
        case OP_MOVEVELOCITY:
            e->angle = argFloat(e, a);
            e->speed = argFloat(e, a + 4);
            {
                fx s, c;
                fxSinCos(e->angle, &s, &c);
                e->axisSpeed = fxVec3(c * e->speed, s * e->speed, fx(0));
            }
            break;
        case OP_MOVEANGULARVELOCITY:
            e->angularVelocity = argFloat(e, a);
            break;
        case OP_MOVESPEED:
            e->speed = argFloat(e, a);
            {
                fx s, c;
                fxSinCos(e->angle, &s, &c);
                e->axisSpeed = fxVec3(c * e->speed, s * e->speed, fx(0));
            }
            break;
        case OP_MOVEACCELERATION:
            e->acceleration = argFloat(e, a);
            break;
        case OP_MOVERAND:
        case OP_MOVERANDINBOUND:
        {
            fx ang = g_Rng.GetRandomF32InRange(FX_2PI);
            e->angle = ang;
            fx s, c;
            fxSinCos(ang, &s, &c);
            e->axisSpeed = fxVec3(c * e->speed, s * e->speed, fx(0));
            break;
        }
        case OP_MOVEATPLAYER:
            // move.pos.x is an angle offset, move.pos.y the speed.
            e->angle = g_Player.AngleToPlayer(&e->position) + argFloat(e, a);
            e->speed = argFloat(e, a + 4);
            {
                fx s, c;
                fxSinCos(e->angle, &s, &c);
                e->axisSpeed = fxVec3(c * e->speed, s * e->speed, fx(0));
            }
            break;

        case OP_MOVEPOSITIONTIMELINEAR:
        case OP_MOVEPOSITIONTIMEDECELERATE:
        case OP_MOVEPOSITIONTIMEDECELERATEFAST:
        case OP_MOVEPOSITIONTIMEACCELERATE:
        case OP_MOVEPOSITIONTIMEACCELERATEFAST:
        {
            // The ALU argument block is `i32 res; arg1; arg2; arg3`, so the
            // duration is at +0 and the destination starts at +4 -- not +8.
            // Reading a word late fed y into x and z (nearly always 0) into y,
            // which parked every scripted move, the boss's entrance included, at
            // the top edge of the playfield.
            e->moveInterpTime = argInt(e, a);
            e->moveInterpTimer = 0;
            e->moveInterpStart = e->position;
            e->moveInterpEnd = fxVec3(argFloat(e, a + 4), argFloat(e, a + 8), argFloat(e, a + 12));
            e->axisSpeed = fxVec3();
            static const u8 kMode[5] = {0, 1, 3, 2, 4};
            e->moveInterpMode = kMode[ins->opCode - OP_MOVEPOSITIONTIMELINEAR];
            break;
        }

        case OP_MOVEDIRTIMEDECELERATE:
        case OP_MOVEDIRTIMEDECELERATEFAST:
        case OP_MOVEDIRTIMEACCELERATE:
        case OP_MOVEDIRTIMEACCELERATEFAST:
        case OP_MOVETIMEDECELERATE:
        case OP_MOVETIMEDECELERATEFAST:
        case OP_MOVETIMEACCELERATE:
        case OP_MOVETIMEACCELERATEFAST:
        {
            // Both families are a *displacement* over `time` frames, easing the
            // same way the position form does: EnemyEclInstr::MoveDirTime and
            // MoveTime both set moveInterp = dir * speed * time / 2 and let the
            // position interpolator carry the enemy there.  The direction form
            // takes the angle at +4 and the speed at +8; the plain form reuses
            // the enemy's current heading and speed and has no further args.
            bool dirForm = ins->opCode <= OP_MOVEDIRTIMEACCELERATEFAST;
            fx angle = dirForm ? argFloat(e, a + 4) : e->angle;
            fx speed = dirForm ? argFloat(e, a + 8) : e->speed;

            e->moveInterpTime = argInt(e, a);
            e->moveInterpTimer = 0;
            e->moveInterpStart = e->position;
            fx s, c;
            fxSinCos(angle, &s, &c);
            fx dist = speed * fx(e->moveInterpTime) / fx(2);
            e->moveInterpEnd = fxVec3(e->position.x + c * dist, e->position.y + s * dist, e->position.z);
            e->axisSpeed = fxVec3();

            int k = dirForm ? (ins->opCode - OP_MOVEDIRTIMEDECELERATE) : (ins->opCode - OP_MOVETIMEDECELERATE);
            static const u8 kMode[4] = {1, 3, 2, 4};
            e->moveInterpMode = kMode[k & 3];
            break;
        }

        case OP_MOVEBOUNDSSET:
            e->lowerMoveLimit = fxVec2(argFloat(e, a), argFloat(e, a + 4));
            e->upperMoveLimit = fxVec2(argFloat(e, a + 8), argFloat(e, a + 12));
            e->moveLimitEnabled = true;
            break;
        case OP_MOVEBOUNDSDISABLE:
            e->moveLimitEnabled = false;
            break;

        // ---- bullets -------------------------------------------------------
        case OP_BULLETFANAIMED:
        case OP_BULLETFAN:
        case OP_BULLETCIRCLEAIMED:
        case OP_BULLETCIRCLE:
        case OP_BULLETOFFSETCIRCLEAIMED:
        case OP_BULLETOFFSETCIRCLE:
        case OP_BULLETRANDOMANGLE:
        case OP_BULLETRANDOMSPEED:
        case OP_BULLETRANDOM:
        {
            EnemyBulletShooter *bp = &e->bulletProps;
            bp->sprite = readI16(a);
            bp->spriteOffset = readI16(a + 2);
            bp->count1 = (i16)argInt(e, a + 4);
            bp->count2 = (i16)argInt(e, a + 8);
            bp->speed1 = argFloat(e, a + 12);
            bp->speed2 = argFloat(e, a + 16);
            bp->angle1 = argFloat(e, a + 20);
            bp->angle2 = argFloat(e, a + 24);
            bp->flags = (u32)readI32(a + 28);
            bp->aimMode = (u16)(ins->opCode - OP_BULLETFANAIMED);
            bp->position = e->position + e->shootOffset;

            // Rank scaling, exactly as the original's BulletRank* helpers.
            if (bp->count1 == 0)
            {
                bp->count1 = (i16)e->BulletRankAmount1(g_GameState.rank);
            }
            if (bp->count2 == 0)
            {
                bp->count2 = (i16)e->BulletRankAmount2(g_GameState.rank);
            }
            if (bp->count1 < 1)
            {
                bp->count1 = 1;
            }
            if (bp->count2 < 1)
            {
                bp->count2 = 1;
            }
            if (bp->speed1.v == 0)
            {
                bp->speed1 = e->BulletRankSpeed(fx(g_GameState.rank));
            }
            if (bp->speed2.v == 0)
            {
                bp->speed2 = bp->speed1;
            }
            e->shootIntervalTimer = 0;
            if (e->shootEnabled)
            {
                g_BulletManager.SpawnBulletPattern(bp);
            }
            break;
        }

        case OP_SHOOTINTERVAL:
            e->shootInterval = argInt(e, a);
            e->shootIntervalTimer = 0;
            break;
        case OP_SHOOTINTERVALDELAYED:
            e->shootInterval = argInt(e, a);
            e->shootIntervalTimer = e->shootInterval;
            break;
        case OP_SHOOTDISABLED:
            e->shootEnabled = false;
            break;
        case OP_SHOOTENABLED:
            e->shootEnabled = true;
            break;
        case OP_SHOOTNOW:
            e->bulletProps.position = e->position + e->shootOffset;
            g_BulletManager.SpawnBulletPattern(&e->bulletProps);
            break;
        case OP_SHOOTOFFSET:
            e->shootOffset = fxVec3(argFloat(e, a), argFloat(e, a + 4), fx(0));
            break;
        case OP_BULLETEFFECTS:
            e->bulletProps.exInts[0] = argInt(e, a);
            e->bulletProps.exInts[1] = argInt(e, a + 4);
            e->bulletProps.exInts[2] = argInt(e, a + 8);
            e->bulletProps.exInts[3] = argInt(e, a + 12);
            e->bulletProps.exFloats[0] = argFloat(e, a + 16);
            e->bulletProps.exFloats[1] = argFloat(e, a + 20);
            e->bulletProps.exFloats[2] = argFloat(e, a + 24);
            e->bulletProps.exFloats[3] = argFloat(e, a + 28);
            break;
        case OP_BULLETCANCEL:
            g_BulletManager.TurnAllBulletsIntoPoints();
            break;
        case OP_BULLETSOUND:
            e->bulletProps.sfx = (i16)readI32(a);
            break;
        case OP_BULLETRANKINFLUENCE:
            e->bulletRankSpeedLow = argFloat(e, a);
            e->bulletRankSpeedHigh = argFloat(e, a + 4);
            e->bulletRankAmount1Low = (i16)argInt(e, a + 8);
            e->bulletRankAmount1High = (i16)argInt(e, a + 12);
            e->bulletRankAmount2Low = (i16)argInt(e, a + 16);
            e->bulletRankAmount2High = (i16)argInt(e, a + 20);
            break;

        // ---- lasers --------------------------------------------------------
        case OP_LASERCREATE:
        case OP_LASERCREATEAIMED:
        {
            EnemyLaserShooter *lp = &e->laserProps;
            lp->sprite = readI16(a);
            lp->spriteOffset = readI16(a + 2);
            lp->angle = argFloat(e, a + 4);
            if (ins->opCode == OP_LASERCREATEAIMED)
            {
                lp->angle += g_Player.AngleToPlayer(&e->position);
            }
            lp->speed = argFloat(e, a + 8);
            lp->startOffset = argFloat(e, a + 12);
            lp->endOffset = argFloat(e, a + 16);
            lp->startLength = argFloat(e, a + 20);
            lp->width = argFloat(e, a + 24);
            lp->startTime = argInt(e, a + 28);
            lp->duration = argInt(e, a + 32);
            lp->stopTime = argInt(e, a + 36);
            lp->grazeDelay = argInt(e, a + 40);
            lp->flags = (u32)readI32(a + 48);
            lp->position = e->position + e->shootOffset;
            e->lasers[e->laserStore & (ENEMY_LASER_SLOTS - 1)] = g_BulletManager.SpawnLaserPattern(lp);
            break;
        }
        case OP_LASERINDEX:
            e->laserStore = argInt(e, a);
            break;
        case OP_LASERCANCEL:
        case OP_LASERCLEARALL:
            for (int i = 0; i < ENEMY_LASER_SLOTS; i++)
            {
                if (e->lasers[i])
                {
                    e->lasers[i]->inUse = 0;
                    e->lasers[i] = NULL;
                }
            }
            break;

        // ---- animation -----------------------------------------------------
        case OP_ANMSETMAIN:
            g_AnmManager.SetAndExecuteScriptIdx(&e->primaryVm, ANM_OFFSET_ENEMY + argInt(e, a));
            break;
        case OP_ANMSETSLOT:
        {
            i32 slot = argInt(e, a);
            i32 script = argInt(e, a + 4);
            if (slot >= 0 && slot < ENEMY_VM_SLOTS)
            {
                g_AnmManager.SetAndExecuteScriptIdx(&e->vms[slot], ANM_OFFSET_ENEMY + script);
            }
            break;
        }
        case OP_ANMSETDEATH:
            e->deathAnm1 = a[0];
            e->deathAnm2 = a[1];
            e->deathAnm3 = a[2];
            break;
        case OP_ANMINTERRUPTMAIN:
            e->primaryVm.pendingInterrupt = (i16)argInt(e, a);
            break;
        case OP_ANMINTERRUPTSLOT:
        {
            i32 slot = argInt(e, a);
            if (slot >= 0 && slot < ENEMY_VM_SLOTS)
            {
                e->vms[slot].pendingInterrupt = (i16)argInt(e, a + 4);
            }
            break;
        }

        // ---- enemy state ---------------------------------------------------
        case OP_ENEMYSETHITBOX:
            e->hitboxSize = fxVec3(argFloat(e, a), argFloat(e, a + 4), argFloat(e, a + 8));
            break;
        case OP_ENEMYFLAGCOLLISION:
            e->flags.noCollision = argInt(e, a) ? 0 : 1;
            break;
        case OP_ENEMYFLAGCANTAKEDAMAGE:
            e->flags.invincible = argInt(e, a) ? 0 : 1;
            break;
        case OP_ENEMYFLAGINTERACTABLE:
            e->flags.interactable = (u8)(argInt(e, a) != 0);
            break;
        case OP_ENEMYFLAGINVISIBLE:
            e->flags.invisible = (u8)(argInt(e, a) != 0);
            break;
        case OP_ENEMYFLAGDEATH:
            e->flags.noDeathAnim = (u8)(argInt(e, a) != 0);
            break;
        case OP_ENEMYLIFESET:
            e->life = argInt(e, a);
            e->maxLife = e->life > 0 ? e->life : 1;
            break;
        case OP_BOSSSET:
            e->flags.isBoss = 1;
            e->bossId = (u8)argInt(e, a);
            bosses[e->bossId & 7] = e;
            g_Gui.bossPresent = true;
            break;
        case OP_BOSSSETLIFECOUNT:
            g_Gui.bossLives = argInt(e, a);
            break;
        case OP_BOSSTIMERSET:
            e->bossTimer = 0;
            g_Gui.spellcardSeconds = argInt(e, a) / 60;
            break;
        case OP_BOSSTIMERCLEAR:
            e->bossTimer = 0;
            break;
        case OP_DEATHCALLBACKSUB:
            e->deathCallbackSub = argInt(e, a);
            break;
        case OP_LIFECALLBACKTHRESHOLD:
            e->lifeCallbackThreshold = argInt(e, a);
            break;
        case OP_LIFECALLBACKSUB:
            e->lifeCallbackSub = argInt(e, a);
            break;
        case OP_TIMERCALLBACKTHRESHOLD:
            e->timerCallbackThreshold = argInt(e, a);
            break;
        case OP_TIMERCALLBACKSUB:
            e->timerCallbackSub = argInt(e, a);
            break;
        case OP_ENEMYINTERRUPTSET:
        {
            i32 sub = argInt(e, a);
            i32 id = argInt(e, a + 4);
            if (id >= 0 && id < 8)
            {
                e->interrupts[id] = sub;
            }
            break;
        }
        case OP_ENEMYINTERRUPT:
            e->runInterrupt = argInt(e, a);
            break;
        case OP_ENEMYCREATE:
        {
            fxVec3 pos(e->position.x + argFloat(e, a + 4), e->position.y + argFloat(e, a + 8),
                       argFloat(e, a + 12));
            SpawnEnemy(readI32(a), &pos, readI16(a + 16), readI16(a + 18), readI32(a + 20));
            break;
        }
        case OP_ENEMYKILLALL:
            KillAll();
            break;

        // ---- spellcards, items, effects ------------------------------------
        case OP_SPELLCARDSTART:
            spellcardActive = true;
            spellcardCapturing = true;
            spellcardUsedBomb = false;
            spellcardId = readI16(a + 2);
            spellcardScore = 1000000;
            g_Gui.bossPresent = true;
            g_Gui.StartSpellcardEffect(&e->position);
            snd::queue(SFX_CAT);
            break;
        case OP_SPELLCARDEND:
            if (spellcardActive && spellcardCapturing && !spellcardUsedBomb)
            {
                g_GameState.spellcardsCaptured++;
                g_GameState.AddScore((u32)spellcardScore);
                fxVec3 p(e->position.x, e->position.y, fx(0));
                g_Ascii.CreatePopup(&p, spellcardScore, 0xFFFFFF60);
            }
            spellcardActive = false;
            spellcardCapturing = false;
            g_BulletManager.TurnAllBulletsIntoPoints();
            break;
        case OP_SPELLCARDFLAGTIMEOUT:
            spellcardCapturing = false;
            break;
        case OP_DROPITEMS:
        {
            i32 n = argInt(e, a);
            for (i32 i = 0; i < n && i < 32; i++)
            {
                g_ItemManager.SpawnItem(&e->position, ITEM_POWER_SMALL, 2);
            }
            break;
        }
        case OP_DROPITEMID:
            e->itemDrop = (i8)argInt(e, a);
            break;
        case OP_EFFECTPARTICLE:
        {
            i32 kind = argInt(e, a);
            i32 n = argInt(e, a + 4);
            u32 col = readU32(a + 8);
            if (n < 1)
            {
                n = 1;
            }
            if (n > 24)
            {
                n = 24;
            }
            g_EffectManager.SpawnParticles((kind <= 1) ? EFFECT_SPARK : EFFECT_ENEMY_DEATH, &e->position, n, col);
            break;
        }
        case OP_EFFECTSOUND:
            snd::queue((SfxId)argInt(e, a));
            break;
        case OP_TIMESET:
            e->ctx.time = argInt(e, a);
            break;
        case OP_STDUNPAUSE:
            g_Stage.Unpause();
            break;

        default:
            // Remaining opcodes are cosmetic (spellcard portraits, debug) and
            // are safe to skip.
            break;
        }

        if (!advanced)
        {
            e->ctx.currentInstr = eclNext(ins);
        }
    }
    e->ctx.time++;
    return false;
}

// ---------------------------------------------------------------- update -----
void EnemyManager::Update(void)
{
    RunTimeline();

    bool anyBoss = false;
    liveCount = 0;

    for (int i = 0; i < ENEMY_MAX; i++)
    {
        Enemy *e = &enemies[i];
        if (!e->flags.active)
        {
            continue;
        }

        // Interrupts requested by ECL or by the manager.
        if (e->runInterrupt > 0 && e->runInterrupt < 8 && e->interrupts[e->runInterrupt] >= 0)
        {
            i32 sub = e->interrupts[e->runInterrupt];
            e->runInterrupt = 0;
            if (e->stackDepth < ECL_STACK_DEPTH)
            {
                e->stack[e->stackDepth++] = e->ctx;
            }
            CallEclSub(&e->ctx, (i16)sub);
        }

        e->HandleLifeCallback();
        e->HandleTimerCallback();

        if (RunEcl(e))
        {
            e->Despawn();
            continue;
        }

        e->Move();
        e->bossTimer++;

        // Periodic shooting from the interval timer.
        if (e->shootInterval > 0 && e->shootEnabled)
        {
            e->shootIntervalTimer++;
            if (e->shootIntervalTimer >= e->shootInterval)
            {
                e->shootIntervalTimer = 0;
                e->bulletProps.position = e->position + e->shootOffset;
                g_BulletManager.SpawnBulletPattern(&e->bulletProps);
            }
        }

        // Damage from player shots.
        if (!e->flags.noCollision && e->flags.interactable)
        {
            int dmg = g_Player.CalcDamageToEnemy(&e->position, &e->hitboxSize);
            if (dmg > 0 && !e->flags.invincible)
            {
                e->life -= dmg;
                snd::queue(SFX_ENEMY_HIT);
                if (e->life <= 0)
                {
                    e->life = 0;
                    if (e->flags.isBoss)
                    {
                        // Bosses run their death callback rather than vanishing.
                        if (e->deathCallbackSub >= 0)
                        {
                            i32 sub = e->deathCallbackSub;
                            e->deathCallbackSub = -1;
                            CallEclSub(&e->ctx, (i16)sub);
                        }
                    }
                    else
                    {
                        g_GameState.AddScore((u32)e->score);
                        g_EffectManager.SpawnParticles(EFFECT_ENEMY_DEATH, &e->position, 1, 0xFFFFFFFF);
                        g_EffectManager.SpawnParticles(EFFECT_SPARK, &e->position, 6, 0xFFFFFFC0);
                        snd::queue(SFX_ENEMY_DEATH);
                        if (e->itemDrop >= 0)
                        {
                            g_ItemManager.SpawnItem(&e->position, (ItemType)e->itemDrop, 0);
                        }
                        else
                        {
                            // No explicit drop: EoSD gives every third such kill
                            // an item off g_RandomItems.  Leaving this out is why
                            // ordinary enemies dropped nothing while the handful
                            // with a scripted drop id still did.
                            if (randomItemSpawnIndex % 3 == 0)
                            {
                                g_EffectManager.SpawnParticles(EFFECT_SPARK, &e->position, 6, 0xFFFFFFFF);
                                g_ItemManager.SpawnItem(&e->position, (ItemType)kRandomItems[randomItemTableIndex], 0);
                                randomItemTableIndex++;
                                if (randomItemTableIndex >= (u16)(sizeof(kRandomItems) / sizeof(kRandomItems[0])))
                                {
                                    randomItemTableIndex = 0;
                                }
                            }
                            randomItemSpawnIndex++;
                        }
                        if (e->deathCallbackSub >= 0)
                        {
                            i32 sub = e->deathCallbackSub;
                            e->deathCallbackSub = -1;
                            if (CallEclSub(&e->ctx, (i16)sub))
                            {
                                e->life = 1;
                                e->flags.invincible = 1;
                                e->flags.noCollision = 1;
                                liveCount++;
                                continue;
                            }
                        }
                        e->Despawn();
                        continue;
                    }
                }
            }
        }

        // Enemies that wander far outside the playfield are dropped.
        if (!e->flags.isBoss && !g_GameState.IsInBounds(e->position.x, e->position.y, fx(128), fx(128)))
        {
            e->Despawn();
            continue;
        }

        g_AnmManager.ExecuteScript(&e->primaryVm);
        for (int k = 0; k < ENEMY_VM_SLOTS; k++)
        {
            if (e->vms[k].currentInstruction)
            {
                g_AnmManager.ExecuteScript(&e->vms[k]);
            }
        }

        if (e->flags.isBoss)
        {
            anyBoss = true;
            g_Gui.SetBossHealth(e->maxLife > 0 ? fx(e->life) / fx(e->maxLife) : fx(0));
            if (g_Gui.spellcardSeconds > 0 && (e->bossTimer % 60) == 0)
            {
                g_Gui.spellcardSeconds--;
            }
        }
        liveCount++;
    }

    if (!anyBoss)
    {
        g_Gui.bossPresent = false;
    }
}

void EnemyManager::KillAll(void)
{
    for (int i = 0; i < ENEMY_MAX; i++)
    {
        Enemy *e = &enemies[i];
        if (e->flags.active && !e->flags.isBoss)
        {
            g_EffectManager.SpawnParticles(EFFECT_ENEMY_DEATH, &e->position, 1, 0xFFFFFFFF);
            e->Despawn();
        }
    }
}

void EnemyManager::OnPlayerDeath(void)
{
    spellcardCapturing = false;
}

void EnemyManager::OnBombUsed(void)
{
    spellcardCapturing = false;
    if (spellcardActive)
    {
        spellcardUsedBomb = true;
    }
}

void EnemyManager::Draw(void)
{
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);
    for (int i = 0; i < ENEMY_MAX; i++)
    {
        Enemy *e = &enemies[i];
        if (!e->flags.active || e->flags.invisible)
        {
            continue;
        }
        e->primaryVm.pos.x = ox + e->position.x;
        e->primaryVm.pos.y = oy + e->position.y;
        e->primaryVm.pos.z = fx(0.3f);
        e->primaryVm.color = e->color;
        g_AnmManager.Draw(&e->primaryVm);

        for (int k = 0; k < ENEMY_VM_SLOTS; k++)
        {
            AnmVm *vm = &e->vms[k];
            if (!vm->sprite)
            {
                continue;
            }
            vm->pos.x = ox + e->position.x + vm->posOffset.x;
            vm->pos.y = oy + e->position.y + vm->posOffset.y;
            vm->pos.z = fx(0.31f);
            g_AnmManager.Draw(vm);
        }
    }
}
