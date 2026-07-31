// Dropped items: power, point, bombs, lives and the point-bullets a bomb makes.
#pragma once

#include "anm.h"
#include "fx.h"

#define ITEM_MAX 384

enum ItemType
{
    ITEM_POWER_SMALL = 0,
    ITEM_POINT = 1,
    ITEM_POWER_BIG = 2,
    ITEM_BOMB = 3,
    ITEM_FULL_POWER = 4,
    ITEM_LIFE = 5,
    ITEM_POINT_BULLET = 6,
    ITEM_NONE = -1,
};

struct Item
{
    AnmVm vm;
    fxVec3 pos;
    fxVec3 startPos;
    fxVec3 targetPos;
    i32 timer;
    i8 itemType;
    i8 inUse;
    i8 state;   // 0 falling, 1 attracted to the player, 2 launched on death, 3 auto-collect
};

struct ItemManager
{
    Item items[ITEM_MAX];
    i32 nextIndex;
    i32 liveCount;

    void Reset(void);
    void SpawnItem(const fxVec3 *position, ItemType type, i32 state);
    void Update(void);
    void Draw(void);
    void RemoveAllItems(void);
    // The "auto-collect line": crossing it pulls every item to the player.
    void CollectAll(void);
};

extern ItemManager g_ItemManager;
