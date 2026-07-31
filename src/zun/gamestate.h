// Global game state: EoSD's GameManager, trimmed to what a DS port needs.
//
// The score tables (Catk/Clrd/Pscr, ~6 KiB of per-character records) are dropped
// for now; they only feed the result screen and the score file.
#pragma once

#include "fx.h"

enum Difficulty
{
    DIFF_EASY = 0,
    DIFF_NORMAL = 1,
    DIFF_HARD = 2,
    DIFF_LUNATIC = 3,
    DIFF_EXTRA = 4,
};

enum StageNumber
{
    STAGE1 = 0,
    STAGE2,
    STAGE3,
    STAGE4,
    STAGE5,
    FINAL_STAGE,
    EXTRA_STAGE,
};

// EoSD's 640x480 layout: the playfield sits at (32,16), sized 384x448.
#define GAME_REGION_LEFT_F fx(32)
#define GAME_REGION_TOP_F fx(16)
#define GAME_REGION_RIGHT_F fx(416)
#define GAME_REGION_BOTTOM_F fx(464)

struct GameState
{
    u32 guiScore;      // the score the HUD is counting up towards `score`
    u32 score;
    u32 nextScoreIncrement;
    u32 highScore;
    Difficulty difficulty;
    i32 grazeInStage;
    i32 grazeInTotal;
    i32 deaths;
    i32 bombsUsed;
    i32 spellcardsCaptured;
    bool isTimeStopped;

    u16 currentPower;  // 0..128
    u16 pointItemsCollectedInStage;
    u16 pointItemsCollected;
    i8 powerItemCountForScore;
    i8 livesRemaining;
    i8 bombsRemaining;
    i8 extraLives;
    u8 character;      // 0 Reimu, 1 Marisa
    u8 shotType;       // 0 A, 1 B
    bool isInMenu;
    bool isGameCompleted;
    bool isInPracticeMode;

    u16 randomSeed;
    u32 gameFrames;
    i32 currentStage;

    // Difficulty rank, EoSD's dynamic difficulty knob.
    i32 rank, maxRank, minRank, subRank;

    void Initialize(void);
    void InitializeStage(void);

    void AddScore(u32 points)
    {
        score += points;
    }
    void IncreaseSubrank(i32 amount);
    void DecreaseSubrank(i32 amount);

    static int CharacterShotType(void);

    // True when a point is inside the playfield expanded by width/height.
    bool IsInBounds(fx x, fx y, fx width, fx height) const;

    void OnPowerItem(void);
    void OnPointItem(fx y);
    void OnFullPower(void);
    void AddLife(void);
    void AddBomb(void);
    void OnGraze(void);

    // Runs the HUD score roll-up; call once per frame.
    void TickScoreDisplay(void);
};

extern GameState g_GameState;
