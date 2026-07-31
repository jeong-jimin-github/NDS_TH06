#include "touchui.h"

#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace touchui
{

namespace
{

PrintConsole s_console;
bool s_ready;

Button s_held = BTN_NONE;
Button s_pressed = BTN_NONE;
bool s_prevTouch;

bool s_focus;
bool s_paused;
bool s_muted;

// Hit zones, matching the artwork laid out by tools/build_ui.py.
struct Zone
{
    u8 x0, x1, y0, y1;
};
const Zone s_zones[BTN_COUNT] = {
    {0, 62, 132, 163},
    {64, 126, 132, 163},
    {128, 190, 132, 163},
    {192, 255, 132, 163},
};

#pragma pack(push, 1)
struct NbgHeader
{
    char magic[4];
    u16 numTiles;
    u16 mapW;
    u16 mapH;
    u16 palLen;
    u16 pad;
};
#pragma pack(pop)

Button zoneAt(int x, int y)
{
    for (int i = 0; i < BTN_COUNT; i++)
    {
        const Zone *z = &s_zones[i];
        if (x >= z->x0 && x <= z->x1 && y >= z->y0 && y <= z->y1)
        {
            return (Button)i;
        }
    }
    return BTN_NONE;
}

} // namespace

bool init(const char *nbgPath)
{
    videoSetModeSub(MODE_0_2D);
    vramSetBankH(VRAM_H_SUB_BG);
    vramSetBankI(VRAM_I_SUB_SPRITE);

    // Text layer first: consoleInit owns palette bank 0 and its own tile/map area.
    consoleInit(&s_console, 0, BgType_Text4bpp, BgSize_T_256x256, 12, 1, false, true);

    FILE *f = fopen(nbgPath, "rb");
    if (!f)
    {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *blob = (u8 *)malloc(size);
    if (!blob)
    {
        fclose(f);
        return false;
    }
    size_t got = fread(blob, 1, size, f);
    fclose(f);
    if (got != (size_t)size)
    {
        free(blob);
        return false;
    }

    const NbgHeader *h = (const NbgHeader *)blob;
    if (memcmp(h->magic, "NBG1", 4) != 0)
    {
        free(blob);
        return false;
    }

    const u16 *map = (const u16 *)(blob + sizeof(NbgHeader));
    const u8 *tiles = (const u8 *)(map + h->mapW * h->mapH);
    const u16 *pal = (const u16 *)(tiles + (u32)h->numTiles * 32);

    int bg = bgInitSub(3, BgType_Text4bpp, BgSize_T_256x256, 6, 0);
    u16 *dstMap = bgGetMapPtr(bg);
    u16 *dstTiles = bgGetGfxPtr(bg);

    dmaCopy(tiles, dstTiles, (u32)h->numTiles * 32);
    for (int y = 0; y < h->mapH; y++)
    {
        for (int x = 0; x < h->mapW; x++)
        {
            // Palette bank 1 keeps the artwork clear of the console's bank 0.
            dstMap[y * 32 + x] = (u16)(map[y * h->mapW + x] | (1 << 12));
        }
    }
    for (int i = 0; i < h->palLen && i < 16; i++)
    {
        BG_PALETTE_SUB[16 + i] = pal[i];
    }

    // The console must sit above the artwork.
    bgSetPriority(bg, 3);
    bgSetPriority(s_console.bgId, 0);

    free(blob);
    s_ready = true;
    return true;
}

Button update(void)
{
    s_pressed = BTN_NONE;
    s_held = BTN_NONE;

    u32 held = keysHeld();
    if (held & KEY_TOUCH)
    {
        touchPosition tp;
        touchRead(&tp);
        s_held = zoneAt(tp.px, tp.py);
        if (!s_prevTouch)
        {
            s_pressed = s_held;
            switch (s_pressed)
            {
            case BTN_FOCUS:
                s_focus = !s_focus;
                break;
            case BTN_PAUSE:
                s_paused = !s_paused;
                break;
            case BTN_MUTE:
                s_muted = !s_muted;
                break;
            default:
                break;
            }
        }
        s_prevTouch = true;
    }
    else
    {
        s_prevTouch = false;
    }
    return s_pressed;
}

Button held(void)
{
    return s_held;
}

namespace
{

void printAt(int row, int col, const char *fmt, i32 value)
{
    iprintf("\x1b[%d;%dH", row, col);
    if (value < 0)
    {
        iprintf("        ");
        return;
    }
    iprintf(fmt, (int)value);
}

} // namespace

void drawStatus(const Status *s)
{
    if (!s_ready)
    {
        return;
    }
    // The console's escape coordinates are 1-based, so rows 5..12 land against
    // the STATUS labels the artwork draws on 8px rows 4..11.  Column 22 leaves an
    // 8-wide field that clears the labels and stops short of the panel border.
    printAt(5, 22, "%8d", s->score);
    printAt(6, 22, "%8d", s->lives);
    printAt(7, 22, "%8d", s->bombs);
    printAt(8, 22, "%8d", s->power);
    printAt(9, 22, "%8d", s->graze);
    printAt(10, 22, "%8d", s->bullets);
    printAt(11, 22, "%8d", s->quads);
    printAt(12, 22, "%7d%%", s->framePercent);

    // Toggle state indicators inside the buttons.
    iprintf("\x1b[19;5H%s", s_focus ? "*" : " ");
    iprintf("\x1b[19;13H%s", s_paused ? "*" : " ");
    iprintf("\x1b[19;21H%s", s_muted ? "*" : " ");
}

void message(const char *text)
{
    if (!s_ready)
    {
        return;
    }
    // Escape row 23 is screen row 22, just under the static footer line; keep
    // inside 30 columns so writing it never wraps and scrolls the console.
    char buf[31];
    int i = 0;
    for (; i < 30 && text[i]; i++)
    {
        buf[i] = text[i];
    }
    for (; i < 30; i++)
    {
        buf[i] = ' ';
    }
    buf[30] = '\0';
    iprintf("\x1b[23;1H%s", buf);
}

bool focusLatched(void)
{
    return s_focus;
}
bool paused(void)
{
    return s_paused;
}
bool muted(void)
{
    return s_muted;
}

} // namespace touchui
