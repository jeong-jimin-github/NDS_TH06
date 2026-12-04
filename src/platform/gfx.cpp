#include "gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace gfx
{

namespace
{

TexSlot s_slots[GFX_MAX_TEXTURES];
int s_polys;
int s_sprites;
u32 s_texBytes;

int s_curTex = -1;
BlendMode s_curBlend = BLEND_NORMAL;
u32 s_curColor = 0xFFFFFFFF;
u8 s_polyId = 1;
bool s_stateValid = false;

// .ntx on-disk layout, mirroring tools/texconv.py::write_ntx.
struct NtxHeader
{
    char magic[4];
    u8 numBands;
    u8 scaleDiv;
    u16 srcW;
    u16 srcH;
};

// The first band begins at byte 10, so its u32 offsets are unaligned.
struct __attribute__((packed)) NtxBand
{
    u16 y0;
    u16 h;
    u16 texW;
    u16 texH;
    u8 fmt;
    u8 flags;
    u16 palLen;
    u32 dataOff;
    u32 palOff;
};

int sizeEnum(int dim)
{
    int e = 0;
    int v = 8;
    while (v < dim && e < 7)
    {
        v <<= 1;
        e++;
    }
    return e;
}

int allocSlot(void)
{
    for (int i = 1; i < GFX_MAX_TEXTURES; i++)
    {
        if (!s_slots[i].used)
        {
            return i;
        }
    }
    return -1;
}

} // namespace

void init(void)
{
    videoSetMode(MODE_0_3D);

    // All four 128 KiB banks go to texture memory (512 KiB); the bottom screen
    // is served by banks H and I, which only the sub engine can see anyway.
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_TEXTURE);
    vramSetBankC(VRAM_C_TEXTURE);
    vramSetBankD(VRAM_D_TEXTURE);
    vramSetBankE(VRAM_E_TEX_PALETTE);
    vramSetBankF(VRAM_F_TEX_PALETTE_SLOT4);
    vramSetBankG(VRAM_G_TEX_PALETTE_SLOT5);

    glInit();
    glEnable(GL_TEXTURE_2D | GL_BLEND);
    glClearColor(0, 0, 0, 31);
    glClearPolyID(63);
    glClearDepth(GL_MAX_DEPTH);
    glViewport(0, 0, 255, 191);

    memset(s_slots, 0, sizeof(s_slots));
    s_slots[0].used = 1; // reserve 0 as "no texture"
}

namespace
{
// Shared by beginFrame and end3D: the orthographic 640x480 setup.
void beginFrameMatricesOnlyImpl(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    // 2.5 x 1.875 world units == 640 x 480 game pixels, see gfx.h.
    glOrthof32(0, floattof32(2.5f), floattof32(1.875f), 0, floattof32(-8.0f), floattof32(8.0f));

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}
} // namespace

void beginFrameMatricesOnly(void)
{
    beginFrameMatricesOnlyImpl();
    s_curTex = -1;
}

void beginFrame(void)
{
    beginFrameMatricesOnlyImpl();

    s_polys = 0;
    s_sprites = 0;
    s_curTex = -1;
    s_stateValid = false;
    s_polyId = 1;
}

void endFrame(bool manualTranslucentSort)
{
    glFlush(manualTranslucentSort ? GL_TRANS_MANUALSORT : 0);
}

int loadNtx(const char *path, int *outCount)
{
    if (outCount)
    {
        *outCount = 0;
    }

    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *blob = (u8 *)malloc(size);
    if (!blob)
    {
        fclose(f);
        return -1;
    }
    if (fread(blob, 1, size, f) != (size_t)size)
    {
        free(blob);
        fclose(f);
        return -1;
    }
    fclose(f);

    const NtxHeader *hdr = (const NtxHeader *)blob;
    if (memcmp(hdr->magic, "NTX1", 4) != 0)
    {
        free(blob);
        return -1;
    }
    const NtxBand *bands = (const NtxBand *)(blob + sizeof(NtxHeader));

    int base = -1;
    int made = 0;
    for (int i = 0; i < hdr->numBands; i++)
    {
        const NtxBand *b = &bands[i];
        int idx = allocSlot();
        if (idx < 0)
        {
            break;
        }
        if (base < 0)
        {
            base = idx;
        }
        else if (idx != base + made)
        {
            // Slots must stay consecutive so sprites can index by band number.
            break;
        }

        int name = 0;
        if (!glGenTextures(1, &name))
        {
            break;
        }
        glBindTexture(0, name);

        // NTX_FMT_A3I5 = 1, NTX_FMT_PAL256 = 2, NTX_FMT_PAL16 = 3 (4bpp, used by
        // the Shift-JIS dialogue font), NTX_FMT_A5I3 = 4 (8 colours + 5-bit
        // alpha, picked by the converter for bands whose alpha matters more
        // than their palette -- the HUD's glowing kanji, mainly).
        int type;
        switch (b->fmt)
        {
        case 1:
            type = GL_RGB32_A3;
            break;
        case 3:
            type = GL_RGB16;
            break;
        case 4:
            type = GL_RGB8_A5;
            break;
        default:
            type = GL_RGB256;
            break;
        }
        int param = TEXGEN_TEXCOORD;
        if (b->flags & 1)
        {
            param |= GL_TEXTURE_COLOR0_TRANSPARENT;
        }
        if (!glTexImage2D(0, 0, (GL_TEXTURE_TYPE_ENUM)type, sizeEnum(b->texW), sizeEnum(b->texH), 0, param,
                          blob + b->dataOff))
        {
            glDeleteTextures(1, &name);
            break;
        }
        glColorTableEXT(0, 0, b->palLen, 0, 0, (const u16 *)(blob + b->palOff));

        s_slots[idx].name = name;
        s_slots[idx].w = b->texW;
        s_slots[idx].h = b->texH;
        s_slots[idx].fmt = b->fmt;
        s_slots[idx].used = 1;
        u32 texelBytes = (b->fmt == 3) ? ((u32)b->texW * b->texH) / 2 : (u32)b->texW * b->texH;
        s_texBytes += texelBytes + b->palLen * 2;
        made++;
    }

    free(blob);
    if (outCount)
    {
        *outCount = made;
    }
    return made > 0 ? base : -1;
}

void freeNtxRange(int base, int count)
{
    for (int i = base; i < base + count && i < GFX_MAX_TEXTURES; i++)
    {
        if (s_slots[i].used && s_slots[i].name)
        {
            glDeleteTextures(1, &s_slots[i].name);
            s_texBytes -= (u32)s_slots[i].w * s_slots[i].h;
        }
        memset(&s_slots[i], 0, sizeof(s_slots[i]));
    }
    s_curTex = -1;
}

void freeAllTextures(void)
{
    glResetTextures();
    memset(s_slots, 0, sizeof(s_slots));
    s_slots[0].used = 1;
    s_texBytes = 0;
    s_curTex = -1;
}

const TexSlot *slot(int idx)
{
    if (idx <= 0 || idx >= GFX_MAX_TEXTURES || !s_slots[idx].used)
    {
        return NULL;
    }
    return &s_slots[idx];
}

namespace
{

// The 3D core has one global blend equation, so additive sprites are approximated
// with translucency.  EoSD uses additive almost exclusively for bright-on-dark
// glows, where the two are visually close; the colour is biased up a little to
// compensate for the missing accumulation.
inline void applyState(int tex, u32 color, BlendMode blend)
{
    u8 a = (u8)(color >> 24);
    u8 r = (u8)(color >> 16);
    u8 g = (u8)(color >> 8);
    u8 b = (u8)color;

    u8 alpha31 = (u8)((a * 31 + 127) / 255);
    if (blend == BLEND_ADDITIVE)
    {
        // Bias toward the source so stacked glows still read as bright.
        alpha31 = (u8)(alpha31 + ((31 - alpha31) >> 2));
    }
    if (alpha31 == 0)
    {
        alpha31 = 1;
    }

    const TexSlot *sl = slot(tex);
    const bool textureHasAlpha = sl && (sl->fmt == 1 || sl->fmt == 4);
    u32 fmt = POLY_MODULATION | POLY_CULL_NONE | POLY_ALPHA(alpha31);
    if (alpha31 < 31 || textureHasAlpha)
    {
        // The DS rejects translucent fragments whose polygon ID matches the
        // one already blended at that pixel. This also applies to A3I5 and
        // A5I3 texels when the polygon's own alpha is 31.
        fmt |= POLY_ID(s_polyId);
        s_polyId++;
        if (s_polyId > 62)
        {
            s_polyId = 1;
        }
    }
    else
    {
        fmt |= POLY_ID(0);
    }
    glPolyFmt(fmt);

    if (tex != s_curTex)
    {
        glBindTexture(0, sl ? sl->name : 0);
        s_curTex = tex;
    }
    glColor3b(r, g, b);
    s_curColor = color;
    s_curBlend = blend;
    s_stateValid = true;
}

} // namespace

void drawSprite(int tex, const fx *xs, const fx *ys, fx z, int u, int v, int w, int h, u32 color, BlendMode blend,
                bool flipX, bool flipY)
{
    if ((color >> 24) == 0)
    {
        return;
    }
    applyState(tex, color, blend);

    int u0 = u, u1 = u + w, v0 = v, v1 = v + h;
    if (flipX)
    {
        int t = u0;
        u0 = u1;
        u1 = t;
    }
    if (flipY)
    {
        int t = v0;
        v0 = v1;
        v1 = t;
    }

    v16 zv = GFX_V16(z.v);

    glBegin(GL_QUADS);
    glTexCoord2t16(inttot16(u0), inttot16(v0));
    glVertex3v16(GFX_V16(xs[0].v), GFX_V16(ys[0].v), zv);
    glTexCoord2t16(inttot16(u1), inttot16(v0));
    glVertex3v16(GFX_V16(xs[1].v), GFX_V16(ys[1].v), zv);
    glTexCoord2t16(inttot16(u1), inttot16(v1));
    glVertex3v16(GFX_V16(xs[3].v), GFX_V16(ys[3].v), zv);
    glTexCoord2t16(inttot16(u0), inttot16(v1));
    glVertex3v16(GFX_V16(xs[2].v), GFX_V16(ys[2].v), zv);
    glEnd();

    s_polys++;
    s_sprites++;
}

void drawRect(fx x0, fx y0, fx x1, fx y1, fx z, u32 color, BlendMode blend)
{
    if ((color >> 24) == 0)
    {
        return;
    }
    applyState(0, color, blend);

    v16 zv = GFX_V16(z.v);
    glBegin(GL_QUADS);
    glVertex3v16(GFX_V16(x0.v), GFX_V16(y0.v), zv);
    glVertex3v16(GFX_V16(x1.v), GFX_V16(y0.v), zv);
    glVertex3v16(GFX_V16(x1.v), GFX_V16(y1.v), zv);
    glVertex3v16(GFX_V16(x0.v), GFX_V16(y1.v), zv);
    glEnd();
    s_polys++;
}

namespace
{
// Playfield in DS screen pixels, from the 0.4x mapping of EoSD's (32,16)+384x448
// region.  glViewport takes an inclusive box with y measured from the bottom.
const int PF_X0 = (GAME_REGION_LEFT * 2) / 5;                        // 12
const int PF_X1 = ((GAME_REGION_LEFT + GAME_REGION_WIDTH) * 2) / 5;  // 166
const int PF_Y0 = (GAME_REGION_TOP * 2) / 5;                         // 6
const int PF_Y1 = ((GAME_REGION_TOP + GAME_REGION_HEIGHT) * 2) / 5;  // 185

void playfieldOrtho(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    // Same 1/256 world scale as the full-screen ortho, restricted to the
    // playfield's slice of game space so vertex coordinates do not change.
    glOrthof32(floattof32(GAME_REGION_LEFT / 256.0f), floattof32((GAME_REGION_LEFT + GAME_REGION_WIDTH) / 256.0f),
               floattof32((GAME_REGION_TOP + GAME_REGION_HEIGHT) / 256.0f), floattof32(GAME_REGION_TOP / 256.0f),
               floattof32(-8.0f), floattof32(8.0f));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}
} // namespace

void beginPlayfield(void)
{
    glViewport(PF_X0, 192 - PF_Y1, PF_X1, 192 - PF_Y0);
    playfieldOrtho();
    s_curTex = -1;
}

void endPlayfield(void)
{
    glViewport(0, 0, 255, 191);
    beginFrameMatricesOnly();
}

void begin3D(fx fogNear, fx fogFar, u32 fogColor)
{
    (void)fogNear;
    (void)fogFar;
    (void)fogColor;

    // EoSD: fov 30 degrees vertical, aspect = playfield width/height, near 100
    // and far 10000 in game units.
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(30.0f, (float)GAME_REGION_WIDTH / (float)GAME_REGION_HEIGHT,
                   100.0f / (float)(1 << GFX_BG_SHIFT), 10000.0f / (float)(1 << GFX_BG_SHIFT));

    // cameraDistance = (height/2) / tan(fov/2) = 224 / tan(15 deg) = 836.13
    const float kCamDist = 836.13f;
    const float kMidX = GAME_REGION_WIDTH / 2.0f;
    const float kMidY = -(GAME_REGION_HEIGHT / 2.0f);
    const float s = 1.0f / (float)(1 << GFX_BG_SHIFT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAtf32(floattof32(kMidX * s), floattof32(kMidY * s), floattof32(-kCamDist * s), floattof32(kMidX * s),
                 floattof32(kMidY * s), 0, 0, floattof32(1.0f), 0);
    s_curTex = -1;
}

void end3D(void)
{
    // Back to the playfield's orthographic setup; the viewport is unchanged.
    playfieldOrtho();
    s_curTex = -1;
}

void drawQuad3D(int tex, const fxVec3 *corners, int u, int v, int w, int h, u32 color, BlendMode blend)
{
    if ((color >> 24) == 0)
    {
        return;
    }
    applyState(tex, color, blend);
    glBegin(GL_QUADS);
    glTexCoord2t16(inttot16(u), inttot16(v));
    glVertex3v16(GFX_BG_V16(corners[0].x.v), GFX_BG_V16(corners[0].y.v), GFX_BG_V16(corners[0].z.v));
    glTexCoord2t16(inttot16(u + w), inttot16(v));
    glVertex3v16(GFX_BG_V16(corners[1].x.v), GFX_BG_V16(corners[1].y.v), GFX_BG_V16(corners[1].z.v));
    glTexCoord2t16(inttot16(u + w), inttot16(v + h));
    glVertex3v16(GFX_BG_V16(corners[2].x.v), GFX_BG_V16(corners[2].y.v), GFX_BG_V16(corners[2].z.v));
    glTexCoord2t16(inttot16(u), inttot16(v + h));
    glVertex3v16(GFX_BG_V16(corners[3].x.v), GFX_BG_V16(corners[3].y.v), GFX_BG_V16(corners[3].z.v));
    glEnd();
    s_polys++;
}

void drawRectGradient(fx x0, fx y0, fx x1, fx y1, fx z, u32 colorLeft, u32 colorRight)
{
    if ((colorLeft >> 24) == 0)
    {
        return;
    }
    // Per-vertex colour, so the polygon format is set here rather than through
    // applyState (which drives one flat glColor3b for the whole quad).
    u8 a = (u8)(colorLeft >> 24);
    u8 alpha31 = (u8)((a * 31 + 127) / 255);
    if (alpha31 == 0)
    {
        alpha31 = 1;
    }
    glPolyFmt(POLY_MODULATION | POLY_CULL_NONE | POLY_ALPHA(alpha31) | POLY_ID(0));
    if (s_curTex != 0)
    {
        glBindTexture(0, 0);
        s_curTex = 0;
    }

    v16 zv = GFX_V16(z.v);
    glBegin(GL_QUADS);
    glColor3b((u8)(colorLeft >> 16), (u8)(colorLeft >> 8), (u8)colorLeft);
    glVertex3v16(GFX_V16(x0.v), GFX_V16(y0.v), zv);
    glColor3b((u8)(colorRight >> 16), (u8)(colorRight >> 8), (u8)colorRight);
    glVertex3v16(GFX_V16(x1.v), GFX_V16(y0.v), zv);
    glVertex3v16(GFX_V16(x1.v), GFX_V16(y1.v), zv);
    glColor3b((u8)(colorLeft >> 16), (u8)(colorLeft >> 8), (u8)colorLeft);
    glVertex3v16(GFX_V16(x0.v), GFX_V16(y1.v), zv);
    glEnd();
    s_polys++;
    s_curColor = 0; // force applyState to reissue glColor3b next time
}

int polysThisFrame(void)
{
    return s_polys;
}
int spritesThisFrame(void)
{
    return s_sprites;
}
u32 textureBytesUsed(void)
{
    return s_texBytes;
}

} // namespace gfx
