// Bitmap text and score popups, from EoSD's AsciiManager.
//
// Glyphs live in ascii.anm as one sprite per character; the sprite index for a
// character is `c - 0x15`, advancing 14 px per glyph and 16 px per line.
//
// Strings are queued during the frame and drawn in one pass, so the renderer can
// keep the same texture bound across a whole HUD's worth of digits.
#pragma once

#include "anm.h"
#include "fx.h"

#define ASCII_MAX_STRINGS 128
#define ASCII_MAX_POPUPS 96
#define ASCII_GLYPH_BASE 0x15
#define ASCII_CHAR_W 14
#define ASCII_LINE_H 16

struct AsciiString
{
    char text[44];
    fxVec3 pos;
    u32 color;
    fx scaleX, scaleY;
};

// The floating "+1000"-style numbers EoSD throws up when items are collected.
struct AsciiPopup
{
    char digits[8];
    fxVec3 pos;
    u32 color;
    i16 timer;
    u8 inUse;
    u8 count;
};

struct AsciiManager
{
    AnmVm vm;
    AsciiString strings[ASCII_MAX_STRINGS];
    i32 numStrings;
    u32 color;
    fx scaleX, scaleY;
    AsciiPopup popups[ASCII_MAX_POPUPS];
    i32 nextPopup;

    void Initialize(void);
    void SetColor(u32 c)
    {
        color = c;
    }
    void SetScale(fx x, fx y)
    {
        scaleX = x;
        scaleY = y;
    }

    void AddString(const fxVec3 *pos, const char *text);
    void AddFormat(const fxVec3 *pos, const char *fmt, ...);

    // EoSD's two popup flavours: 1 counts up from the spawn point, 2 drifts.
    void CreatePopup(const fxVec3 *pos, i32 value, u32 color);

    void UpdatePopups(void);
    void DrawStrings(void);
    void DrawPopups(void);
    void Clear(void)
    {
        numStrings = 0;
    }
};

extern AsciiManager g_Ascii;
