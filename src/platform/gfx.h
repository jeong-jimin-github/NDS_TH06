// NDS rendering back end for the EoSD port.
//
// Screen mapping
// --------------
// EoSD renders into a 640x480 space with the playfield at (32,16) sized 384x448.
// The DS top screen is 256x192, and 256/640 == 192/480 == 0.4 exactly, so the
// entire original layout maps onto the DS with one uniform 2/5 scale -- no
// re-layout, and 4:3 is preserved.
//
// Vertex units
// ------------
// The 3D core takes v16 vertices in 4.12 fixed point, so it cannot be fed pixel
// coordinates directly (they would overflow +-8.0).  Game coordinates are held in
// 20.12 fixed point, and the projection is set so that converting one to the
// other is a single `>> 8`:
//
//     v16 = gameFixed >> 8      -> 16 v16 units per game pixel
//     640 game px * 16 / 4096   = 2.5 world units across
//     480 game px * 16 / 4096   = 1.875 world units down
//
// That leaves 1/16 game px (1/40 screen px) of subpixel resolution and +-2048
// game px of off-screen headroom before the 16-bit vertex field saturates.
#pragma once

#include "fx.h"

#define GAME_W 640
#define GAME_H 480

#define GAME_REGION_LEFT 32
#define GAME_REGION_TOP 16
#define GAME_REGION_WIDTH 384
#define GAME_REGION_HEIGHT 448

// game-space fixed -> v16
#define GFX_V16(fxv) ((v16)((fxv) >> 8))

#define GFX_MAX_TEXTURES 160

namespace gfx
{

enum BlendMode
{
    BLEND_NORMAL = 0, // src*a + dst*(1-a)
    BLEND_ADDITIVE = 1,
};

struct TexSlot
{
    int name;   // libnds texture name, 0 when unused
    u16 w, h;   // padded footprint in texels
    u8 fmt;     // GL_RGB32_A3 / GL_RGB256
    u8 used;
};

void init(void);

// Begin/end a top-screen frame.  beginFrame resets the orthographic projection
// and per-frame state; endFrame issues the flush.
void beginFrame(void);
void endFrame(bool manualTranslucentSort);

// Load a converted .ntx.  Returns the first of `outCount` consecutive texture
// slots (one per palette band), or -1 on failure.
int loadNtx(const char *path, int *outCount);
void freeNtxRange(int base, int count);
void freeAllTextures(void);

const TexSlot *slot(int idx);

// Emit one textured quad.  Corners are in game-space 20.12 fixed and are given
// in EoSD's vertex order: 0=top-left, 1=top-right, 2=bottom-left, 3=bottom-right.
// `u,v,w,h` are texel coordinates inside slot `tex`.  `color` is ARGB8888 as the
// ANM VM stores it.
void drawSprite(int tex, const fx *xs, const fx *ys, fx z, int u, int v, int w, int h, u32 color, BlendMode blend,
                bool flipX, bool flipY);

// Untextured filled quad in game space, used for fades and letterboxing.
void drawRect(fx x0, fx y0, fx x1, fx y1, fx z, u32 color, BlendMode blend);

// Horizontal two-colour gradient quad; the HUD power bar needs one.
void drawRectGradient(fx x0, fx y0, fx x1, fx y1, fx z, u32 colorLeft, u32 colorRight);

// --- 3D stage background -----------------------------------------------------
// The stage backdrop is real 3D geometry with a scripted camera.  It shares the
// vertex scale with the 2D path (v16 = fixed >> 8, i.e. 256 world units per
// world unit), so STD coordinates up to +-2048 fit inside v16's +-8.0 range.
// Restrict rendering to the playfield.  EoSD masks everything outside the
// 384x448 region with a D3D viewport rather than with depth, and the DS's
// glViewport clips the same way -- so the projection is narrowed to the
// playfield's slice of game space at the same time, keeping coordinates
// unchanged for callers.
void beginPlayfield(void);
void endPlayfield(void);

// The stage backdrop's 3D pass.  EoSD keeps the eye fixed at
// (192, -224, -cameraDistance) looking at (192, -224, 0) and translates the
// whole world by the stage camera position instead of moving the eye, so
// begin3D takes no camera argument.
//
// Background vertices use a coarser scale than the 2D path: STD z reaches
// several thousand game units, which would overflow v16's +-8.0 at 1/256.
#define GFX_BG_SHIFT 10
#define GFX_BG_V16(fxv) ((v16)((fxv) >> GFX_BG_SHIFT))

void begin3D(fx fogNear, fx fogFar, u32 fogColor);
void end3D(void);
void drawQuad3D(int tex, const fxVec3 *corners, int u, int v, int w, int h, u32 color, BlendMode blend);

// Diagnostics
int polysThisFrame(void);
int spritesThisFrame(void);
u32 textureBytesUsed(void);

} // namespace gfx
