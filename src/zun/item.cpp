#include "item.h"

#include "anmidx.h"
#include "ascii.h"
#include "gamestate.h"
#include "gui.h"
#include "platform/sound.h"
#include "player.h"

#include <string.h>

ItemManager g_ItemManager;

// etama3 script 21 onwards holds one script per item type.
#define ITEM_SCRIPT_BASE (ANM_OFFSET_BULLET3 + 21)

void ItemManager::Reset(void)
{
    memset(items, 0, sizeof(items));
    nextIndex = 0;
    liveCount = 0;
}

void ItemManager::SpawnItem(const fxVec3 *position, ItemType type, i32 state)
{
    for (int tries = 0; tries < ITEM_MAX; tries++)
    {
        Item *it = &items[nextIndex];
        nextIndex = (nextIndex + 1) % ITEM_MAX;
        if (it->inUse)
        {
            continue;
        }
        memset(it, 0, sizeof(*it));
        it->inUse = 1;
        it->itemType = (i8)type;
        it->state = (i8)state;
        it->pos = *position;
        it->startPos = *position;
        it->timer = 0;
        g_AnmManager.SetAndExecuteScriptIdx(&it->vm, ITEM_SCRIPT_BASE + (int)type);
        if (state == 2)
        {
            // Death drop: thrown upwards in a spread.
            it->targetPos.x = position->x + fx::raw((i32)g_Rng.GetRandomU16InRange(192 << 12) - (96 << 12));
            it->targetPos.y = position->y - fx(64) - fx::raw(g_Rng.GetRandomU16InRange(64 << 12));
        }
        return;
    }
}

void ItemManager::RemoveAllItems(void)
{
    for (int i = 0; i < ITEM_MAX; i++)
    {
        items[i].inUse = 0;
    }
    liveCount = 0;
}

void ItemManager::CollectAll(void)
{
    for (int i = 0; i < ITEM_MAX; i++)
    {
        if (items[i].inUse && items[i].state != 2)
        {
            items[i].state = 3;
        }
    }
}

void ItemManager::Update(void)
{
    liveCount = 0;

    // EoSD's auto-collect line: gathering above it sucks in everything.
    if (g_Player.IsAlive() && g_Player.positionCenter.y < fx(128))
    {
        CollectAll();
    }

    for (int i = 0; i < ITEM_MAX; i++)
    {
        Item *it = &items[i];
        if (!it->inUse)
        {
            continue;
        }
        it->timer++;

        switch (it->state)
        {
        case 0: // falling, accelerating downward and capped
        {
            fx vy = fx(it->timer) * fx(0.05f) - fx(1.5f);
            if (vy > fx(2.5f))
            {
                vy = fx(2.5f);
            }
            it->pos.y += vy;
            break;
        }
        case 1: // homing on the player
        {
            fx dx = g_Player.positionCenter.x - it->pos.x;
            fx dy = g_Player.positionCenter.y - it->pos.y;
            fx len = fxSqrt(dx * dx + dy * dy);
            if (len < fx(1))
            {
                len = fx(1);
            }
            it->pos.x += dx * fx(8) / len;
            it->pos.y += dy * fx(8) / len;
            break;
        }
        case 2: // launched from a death, arcs to targetPos then falls
        {
            if (it->timer <= 20)
            {
                fx t = fx(it->timer) / fx(20);
                it->pos.x = it->startPos.x + (it->targetPos.x - it->startPos.x) * t;
                it->pos.y = it->startPos.y + (it->targetPos.y - it->startPos.y) * t;
            }
            else
            {
                it->state = 0;
                it->timer = 0;
            }
            break;
        }
        case 3: // auto-collect
        {
            fx dx = g_Player.positionCenter.x - it->pos.x;
            fx dy = g_Player.positionCenter.y - it->pos.y;
            fx len = fxSqrt(dx * dx + dy * dy);
            if (len < fx(1))
            {
                len = fx(1);
            }
            it->pos.x += dx * fx(12) / len;
            it->pos.y += dy * fx(12) / len;
            break;
        }
        default:
            break;
        }

        // Off the bottom of the playfield: gone.
        if (it->pos.y > fx(GAME_REGION_HEIGHT + 32))
        {
            it->inUse = 0;
            continue;
        }

        // ---- pickup --------------------------------------------------------
        fxVec3 size(fx(16), fx(16), fx(0));
        if (it->state != 2 && g_Player.CalcItemBoxCollision(&it->pos, &size))
        {
            switch (it->itemType)
            {
            case ITEM_POWER_SMALL:
                g_GameState.OnPowerItem();
                g_Gui.MarkPowerDirty();
                break;
            case ITEM_POWER_BIG:
                for (int k = 0; k < 8; k++)
                {
                    g_GameState.OnPowerItem();
                }
                g_Gui.MarkPowerDirty();
                break;
            case ITEM_FULL_POWER:
                g_GameState.currentPower = 128;
                g_GameState.OnFullPower();
                g_Gui.MarkPowerDirty();
                break;
            case ITEM_POINT:
            {
                u32 before = g_GameState.score;
                g_GameState.OnPointItem(it->pos.y);
                g_Ascii.CreatePopup(&it->pos, (i32)(g_GameState.score - before), 0xFFFFFF80);
                g_Gui.MarkPointDirty();
                break;
            }
            case ITEM_BOMB:
                g_GameState.AddBomb();
                g_Gui.MarkBombsDirty();
                break;
            case ITEM_LIFE:
                g_GameState.AddLife();
                g_Gui.MarkLivesDirty();
                break;
            case ITEM_POINT_BULLET:
                g_GameState.AddScore(100);
                break;
            default:
                break;
            }
            snd::queue(SFX_ITEM);
            it->inUse = 0;
            continue;
        }

        // Items within the grab radius start homing.
        if (it->state == 0)
        {
            fx dx = g_Player.positionCenter.x - it->pos.x;
            fx dy = g_Player.positionCenter.y - it->pos.y;
            if (fxAbs(dx) < fx(24) && fxAbs(dy) < fx(24))
            {
                it->state = 1;
            }
        }

        g_AnmManager.ExecuteScript(&it->vm);
        liveCount++;
    }
}

void ItemManager::Draw(void)
{
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);
    for (int i = 0; i < ITEM_MAX; i++)
    {
        Item *it = &items[i];
        if (!it->inUse)
        {
            continue;
        }
        it->vm.pos.x = ox + it->pos.x;
        it->vm.pos.y = oy + it->pos.y;
        it->vm.pos.z = fx(0.2f);
        g_AnmManager.Draw(&it->vm);
    }
}
