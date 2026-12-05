// Game flow: title, character select, stage progression, screen fades.
//
// EoSD's MainMenu.cpp / ResultScreen.cpp are 150 KiB of ANM-driven menu layout.
// This DS menu uses the existing title assets and drives the same GameState
// the stages read.
#pragma once

#include "fx.h"

enum FlowState
{
    FLOW_TITLE = 0,
    FLOW_MAINMENU,
    FLOW_CHARSELECT,
    FLOW_DIFFICULTY,
    FLOW_STAGESELECT,   // practice mode only
    FLOW_LOADING,
    FLOW_PLAYING,
    FLOW_STAGE_CLEAR,
    FLOW_GAME_OVER,
    FLOW_ALL_CLEAR,
    FLOW_ENDING,
    FLOW_MUSICROOM,
    FLOW_REPLAYMENU,
    FLOW_SCORES,
    FLOW_OPTIONS,
    FLOW_QUIT,
};

enum PlayMode
{
    MODE_NORMAL = 0,
    MODE_EXTRA,
    MODE_PRACTICE,
    MODE_REPLAY,
    MODE_SCORES,
    MODE_MUSIC,
    MODE_OPTIONS,
    MODE_QUIT,
    MODE_COUNT,
};

struct GameFlow
{
    FlowState state;
    i32 timer;
    i32 cursor;
    PlayMode mode;
    i32 practiceStage;

    // Fade: alpha runs 0..255, direction -1 fading in, +1 fading out.
    i32 fadeAlpha;
    i32 fadeDir;
    i32 fadeSpeed;
    u32 fadeColor;
    FlowState pendingState;

    int backdropTex;
    int backdropCount;
    const char *backdropName;

    void Initialize(void);
    void Update(void);
    void Draw(void);

    void FadeTo(FlowState next, i32 frames, u32 color);
    bool Busy(void) const
    {
        return fadeDir != 0;
    }
    bool InGame(void) const
    {
        return state == FLOW_PLAYING;
    }

    void SetBackdrop(const char *name);
    void ReleaseBackdrop(void);
    void StartStage(int stage);
};

extern GameFlow g_Flow;
