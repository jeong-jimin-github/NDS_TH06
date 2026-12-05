// Shift-JIS text rendering for EoSD's dialogue.
//
// ascii.anm only covers Latin, so the Japanese dialogue uses a purpose-built
// atlas (tools/build_msgfont.py): every character the msg?.dat files actually
// use, rendered with MS Gothic into one 512x256 4bpp texture, indexed by a
// sorted table of Shift-JIS codes.
#pragma once

#include "fx.h"

namespace msgfont
{

bool load(const char *ntxPath, const char *idxPath);
void release(void);

// Draw a Shift-JIS string in 640x480 game space.  `size` is the cell size in
// game pixels (the atlas cell is 12, so 30 renders at 12 screen px).
// Returns the advance width in game pixels.
// Latin labels can use a wider advance than the default half-cell spacing.
int draw(const char *sjis, fx x, fx y, fx z, fx size, u32 color, int latinAdvance = 0);

// Advance width without drawing, for centring.
int measure(const char *sjis, fx size);

// Copy a display line into a buffer of at least columns + 1 bytes. Columns
// are half-width cells. Return the start of the next line or the terminator.
const char *wrapLine(const char *sjis, char *line, int columns);

bool ready(void);

} // namespace msgfont
