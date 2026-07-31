#include "ascii.h"

#include "anmidx.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

AsciiManager g_Ascii;

void AsciiManager::Initialize(void)
{
    memset(this, 0, sizeof(*this));
    color = 0xFFFFFFFF;
    scaleX = fx(1);
    scaleY = fx(1);
    vm.Initialize();
    vm.flags |= AnmVmFlag_AnchorLeft | AnmVmFlag_AnchorTop;
    g_AnmManager.SetActiveSprite(&vm, ANM_OFFSET_ASCII + 0x20);
    vm.pos.z = fx(0.1f);
}

void AsciiManager::AddString(const fxVec3 *pos, const char *text)
{
    if (numStrings >= ASCII_MAX_STRINGS)
    {
        return;
    }
    AsciiString *s = &strings[numStrings++];
    // Bounded, unlike the original's strcpy.
    size_t n = strlen(text);
    if (n >= sizeof(s->text))
    {
        n = sizeof(s->text) - 1;
    }
    memcpy(s->text, text, n);
    s->text[n] = '\0';
    s->pos = *pos;
    s->color = color;
    s->scaleX = scaleX;
    s->scaleY = scaleY;
}

void AsciiManager::AddFormat(const fxVec3 *pos, const char *fmt, ...)
{
    char buf[40];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    AddString(pos, buf);
}

void AsciiManager::CreatePopup(const fxVec3 *pos, i32 value, u32 col)
{
    // Find a free slot starting from the rolling cursor.
    for (int tries = 0; tries < ASCII_MAX_POPUPS; tries++)
    {
        AsciiPopup *p = &popups[nextPopup];
        nextPopup = (nextPopup + 1) % ASCII_MAX_POPUPS;
        if (p->inUse)
        {
            continue;
        }
        snprintf(p->digits, sizeof(p->digits), "%d", (int)value);
        p->count = (u8)strlen(p->digits);
        p->pos = *pos;
        // Centre the number on the spawn point.
        p->pos.x -= fx(p->count * ASCII_CHAR_W / 2);
        p->color = col;
        p->timer = 0;
        p->inUse = 1;
        return;
    }
}

void AsciiManager::UpdatePopups(void)
{
    for (int i = 0; i < ASCII_MAX_POPUPS; i++)
    {
        AsciiPopup *p = &popups[i];
        if (!p->inUse)
        {
            continue;
        }
        p->timer++;
        p->pos.y -= fx(0.5f);
        if (p->timer >= 40)
        {
            p->inUse = 0;
        }
    }
}

void AsciiManager::DrawStrings(void)
{
    vm.flags |= AnmVmFlag_Visible | AnmVmFlag_AnchorLeft | AnmVmFlag_AnchorTop;
    for (i32 i = 0; i < numStrings; i++)
    {
        const AsciiString *s = &strings[i];
        vm.scaleX = s->scaleX;
        vm.scaleY = s->scaleY;
        vm.color = s->color;
        vm.pos = s->pos;
        fx advance = fx(ASCII_CHAR_W) * s->scaleX;
        const u8 *t = (const u8 *)s->text;
        while (*t)
        {
            if (*t == '\n')
            {
                vm.pos.y += fx(ASCII_LINE_H) * s->scaleY;
                vm.pos.x = s->pos.x;
            }
            else if (*t == ' ')
            {
                vm.pos.x += advance;
            }
            else
            {
                int idx = (int)*t - ASCII_GLYPH_BASE + ANM_OFFSET_ASCII;
                if (idx >= 0 && idx < ANM_MAX_SPRITES && g_AnmManager.sprites[idx].tex >= 0)
                {
                    vm.sprite = &g_AnmManager.sprites[idx];
                    g_AnmManager.DrawNoRotation(&vm);
                }
                vm.pos.x += advance;
            }
            t++;
        }
    }
    numStrings = 0;
}

void AsciiManager::DrawPopups(void)
{
    // Popups are spawned at an item's or a bullet's playfield coordinate, so they
    // need the same game-region origin every other playfield entity applies
    // (ItemManager::Draw, EnemyManager::Draw).  Without it a popup landed 32x16
    // px up and to the left of what it was reporting, and one raised near the top
    // of the playfield fell outside the playfield viewport and was clipped away
    // entirely -- which is where point items are collected.
    const fx ox = fx(GAME_REGION_LEFT);
    const fx oy = fx(GAME_REGION_TOP);
    // A fixed z as well: p->pos carries the *item's* z, which is 0 for anything
    // the stage spawns, putting the digits behind the sprites they annotate.
    const fx z = fx(0.45f);

    vm.flags |= AnmVmFlag_Visible | AnmVmFlag_AnchorLeft | AnmVmFlag_AnchorTop;
    vm.scaleX = fx(0.8f);
    vm.scaleY = fx(0.8f);
    for (int i = 0; i < ASCII_MAX_POPUPS; i++)
    {
        const AsciiPopup *p = &popups[i];
        if (!p->inUse)
        {
            continue;
        }
        // Fade out over the last third of the lifetime.
        u32 alpha = 255;
        if (p->timer > 26)
        {
            alpha = (u32)((40 - p->timer) * 255 / 14);
        }
        vm.color = (p->color & 0x00FFFFFF) | (alpha << 24);
        vm.pos = fxVec3(ox + p->pos.x, oy + p->pos.y, z);
        const u8 *t = (const u8 *)p->digits;
        while (*t)
        {
            int idx = (int)*t - ASCII_GLYPH_BASE + ANM_OFFSET_ASCII;
            if (idx >= 0 && idx < ANM_MAX_SPRITES && g_AnmManager.sprites[idx].tex >= 0)
            {
                vm.sprite = &g_AnmManager.sprites[idx];
                g_AnmManager.DrawNoRotation(&vm);
            }
            vm.pos.x += fx(ASCII_CHAR_W) * fx(0.8f);
            t++;
        }
    }
    vm.scaleX = fx(1);
    vm.scaleY = fx(1);
}
