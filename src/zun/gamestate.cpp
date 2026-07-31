#include "gamestate.h"

#include "platform/gfx.h" // GAME_REGION_* playfield geometry
#include "platform/sound.h"

#include <string.h>

GameState g_GameState;

// EoSD's extend thresholds and the HUD's maximum per-frame score roll.
static const u32 kExtraLifeScores[5] = {10000000u, 20000000u, 40000000u, 60000000u, 1900000000u};
#define GUI_SCORE_STEP 78910
#define MAX_LIVES 8
#define MAX_SCORE 999999999u

void GameState::Initialize(void)
{
    memset(this, 0, sizeof(*this));
    difficulty = DIFF_NORMAL;
    livesRemaining = 2;
    bombsRemaining = 3;
    currentPower = 0;
    randomSeed = 0x1234;
    highScore = 100000;

    // Rank window per difficulty, from GameManager::AddedCallback.
    switch (difficulty)
    {
    case DIFF_EASY:
        rank = 8;
        minRank = 0;
        maxRank = 16;
        break;
    case DIFF_NORMAL:
        rank = 12;
        minRank = 0;
        maxRank = 24;
        break;
    case DIFF_HARD:
        rank = 20;
        minRank = 12;
        maxRank = 28;
        break;
    case DIFF_LUNATIC:
        rank = 24;
        minRank = 24;
        maxRank = 32;
        break;
    default:
        rank = 24;
        minRank = 24;
        maxRank = 32;
        break;
    }
    subRank = 0;
}

void GameState::InitializeStage(void)
{
    grazeInStage = 0;
    pointItemsCollectedInStage = 0;
    gameFrames = 0;
}

int GameState::CharacterShotType(void)
{
    return g_GameState.shotType + g_GameState.character * 2;
}

void GameState::IncreaseSubrank(i32 amount)
{
    subRank += amount;
    while (subRank >= 100)
    {
        rank++;
        subRank -= 100;
    }
    if (rank > maxRank)
    {
        rank = maxRank;
    }
}

void GameState::DecreaseSubrank(i32 amount)
{
    subRank -= amount;
    while (subRank < 0)
    {
        rank--;
        subRank += 100;
    }
    if (rank < minRank)
    {
        rank = minRank;
    }
}

bool GameState::IsInBounds(fx x, fx y, fx width, fx height) const
{
    // Coordinates here are playfield-relative, as in the original.
    fx hw = width / fx(2);
    fx hh = height / fx(2);
    if (x + hw < fx(0))
    {
        return false;
    }
    if (x - hw > fx(GAME_REGION_WIDTH))
    {
        return false;
    }
    if (y + hh < fx(0))
    {
        return false;
    }
    if (y - hh > fx(GAME_REGION_HEIGHT))
    {
        return false;
    }
    return true;
}

void GameState::OnPowerItem(void)
{
    if (currentPower < 128)
    {
        currentPower++;
        if (currentPower == 128)
        {
            OnFullPower();
        }
        else if (currentPower == 8 || currentPower == 16 || currentPower == 32 || currentPower == 48 ||
                 currentPower == 64 || currentPower == 80 || currentPower == 96 || currentPower == 128)
        {
            snd::queue(SFX_POWERUP);
        }
        IncreaseSubrank(1);
    }
    else
    {
        // At full power a power item is worth score instead.
        powerItemCountForScore++;
        AddScore(10 * powerItemCountForScore);
    }
}

void GameState::OnFullPower(void)
{
    snd::queue(SFX_POWERUP);
    IncreaseSubrank(10);
}

// Point items are worth more the higher up the screen they are collected.
void GameState::OnPointItem(fx y)
{
    pointItemsCollectedInStage++;
    pointItemsCollected++;
    i32 bonus;
    if (y < fx(128))
    {
        bonus = 10000 + pointItemsCollectedInStage * 10;
    }
    else
    {
        i32 yi = y.toInt();
        bonus = (GAME_REGION_HEIGHT - yi) * 8;
        if (bonus < 0)
        {
            bonus = 0;
        }
    }
    AddScore((u32)bonus);
    IncreaseSubrank(1);
}

void GameState::AddLife(void)
{
    if (livesRemaining < MAX_LIVES)
    {
        livesRemaining++;
        snd::queue(SFX_EXTEND);
    }
    IncreaseSubrank(200);
}

void GameState::AddBomb(void)
{
    if (bombsRemaining < MAX_LIVES)
    {
        bombsRemaining++;
        snd::queue(SFX_EXTEND);
    }
}

void GameState::OnGraze(void)
{
    grazeInStage++;
    grazeInTotal++;
    AddScore(500);
    IncreaseSubrank(1);
    snd::queue(SFX_GRAZE);
}

void GameState::TickScoreDisplay(void)
{
    if (score > MAX_SCORE)
    {
        score = MAX_SCORE - 9;
    }
    if (guiScore != score)
    {
        if (score < guiScore)
        {
            score = guiScore;
        }
        u32 step = (score - guiScore) >> 5;
        if (step >= GUI_SCORE_STEP)
        {
            step = GUI_SCORE_STEP;
        }
        else if (step < 10)
        {
            step = 10;
        }
        step -= step % 10;

        if (nextScoreIncrement < step)
        {
            nextScoreIncrement = step;
        }
        if (guiScore + nextScoreIncrement > score)
        {
            nextScoreIncrement = score - guiScore;
        }
        guiScore += nextScoreIncrement;
        if (guiScore >= score)
        {
            nextScoreIncrement = 0;
            guiScore = score;
        }
    }
    else
    {
        nextScoreIncrement = 0;
    }

    if (extraLives >= 0 && extraLives < 5 && kExtraLifeScores[extraLives] <= guiScore)
    {
        AddLife();
        extraLives++;
    }
    if (highScore < guiScore)
    {
        highScore = guiScore;
    }
    gameFrames++;
}
