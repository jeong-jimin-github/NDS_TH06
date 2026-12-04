#include "msgfont.h"

#include "platform/gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace msgfont
{

namespace
{

int s_tex = -1;
int s_texCount;
u16 *s_codes;   // sorted Shift-JIS codes; the array index is the atlas cell
int s_count;
int s_cell = 12;
int s_cols;

// Shift-JIS lead bytes: 0x81..0x9F and 0xE0..0xEF are the first of a pair;
// 0xA1..0xDF are single-byte half-width katakana.
inline bool isLeadByte(u8 b)
{
    return (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC);
}

int findCell(u16 code)
{
    int lo = 0, hi = s_count - 1;
    while (lo <= hi)
    {
        int mid = (lo + hi) >> 1;
        if (s_codes[mid] == code)
        {
            return mid;
        }
        if (s_codes[mid] < code)
        {
            lo = mid + 1;
        }
        else
        {
            hi = mid - 1;
        }
    }
    return -1;
}

} // namespace

bool ready(void)
{
    return s_tex > 0 && s_codes != NULL;
}

bool load(const char *ntxPath, const char *idxPath)
{
    release();

    FILE *f = fopen(idxPath, "rb");
    if (!f)
    {
        return false;
    }
    char magic[4];
    u16 cell = 0, count = 0;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "MFN1", 4) != 0 || fread(&cell, 2, 1, f) != 1 ||
        fread(&count, 2, 1, f) != 1 || count == 0)
    {
        fclose(f);
        return false;
    }
    s_codes = (u16 *)malloc(count * sizeof(u16));
    if (!s_codes || fread(s_codes, 2, count, f) != count)
    {
        free(s_codes);
        s_codes = NULL;
        fclose(f);
        return false;
    }
    fclose(f);
    s_count = count;
    s_cell = cell;

    s_tex = gfx::loadNtx(ntxPath, &s_texCount);
    if (s_tex < 0)
    {
        free(s_codes);
        s_codes = NULL;
        return false;
    }
    const gfx::TexSlot *sl = gfx::slot(s_tex);
    s_cols = sl ? (sl->w / s_cell) : 42;
    return true;
}

void release(void)
{
    if (s_tex > 0)
    {
        gfx::freeNtxRange(s_tex, s_texCount);
    }
    s_tex = -1;
    s_texCount = 0;
    if (s_codes)
    {
        free(s_codes);
        s_codes = NULL;
    }
    s_count = 0;
}

int measure(const char *sjis, fx size)
{
    int full = size.toInt();
    int half = full / 2;
    int w = 0;
    const u8 *p = (const u8 *)sjis;
    while (*p)
    {
        if (isLeadByte(p[0]) && p[1])
        {
            p += 2;
            w += full;
        }
        else
        {
            p += 1;
            w += half;
        }
    }
    return w;
}

const char *wrapLine(const char *sjis, char *line, int columns)
{
    const char *end = sjis;
    while (*end && *end != '\n')
    {
        const u8 byte = (u8)*end;
        const int width = byte < 0x80 ? 1 : 2;
        if (columns < width)
        {
            break;
        }
        columns -= width;
        end += isLeadByte(byte) && end[1] && end[1] != '\n' ? 2 : 1;
    }
    memcpy(line, sjis, end - sjis);
    line[end - sjis] = '\0';
    return *end == '\n' ? end + 1 : end;
}

int draw(const char *sjis, fx x, fx y, fx z, fx size, u32 color)
{
    if (!ready())
    {
        return 0;
    }
    fx cx = x;
    const u8 *p = (const u8 *)sjis;
    while (*p)
    {
        u16 code;
        if (isLeadByte(p[0]) && p[1])
        {
            code = (u16)((p[0] << 8) | p[1]);
            p += 2;
        }
        else
        {
            code = p[0];
            p += 1;
        }

        // Latin glyphs are half-width in MS Gothic; advancing a full cell for
        // them leaves gaping words, so they step half as far.
        fx advance = (code < 0x80) ? (size / fx(2)) : size;

        int cell = findCell(code);
        if (cell >= 0)
        {
            int u = (cell % s_cols) * s_cell;
            int v = (cell / s_cols) * s_cell;
            fx gw = (code < 0x80) ? size : size;
            fx xs[4] = {cx, cx + gw, cx, cx + gw};
            fx ys[4] = {y, y, y + size, y + size};
            gfx::drawSprite(s_tex, xs, ys, z, u, v, s_cell, s_cell, color, gfx::BLEND_NORMAL, false, false);
        }
        cx += advance;
    }
    return (cx - x).toInt();
}

} // namespace msgfont
