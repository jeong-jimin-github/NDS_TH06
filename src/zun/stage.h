// The scrolling 3D stage backdrop, driven by an STD script.
//
// STD holds a list of objects (each a bag of textured quads), a list of object
// instances placed in world space, and a keyframe script that moves the camera
// and animates the fog.
#pragma once

#include "anm.h"
#include "fx.h"

#define STAGE_MAX_QUAD_VMS 512

// Backdrop polygon budget per frame.  The DS retains 2048 polygons and 6144
// vertices per frame; a busy stage 1 scene wants ~300 backdrop quads and a dense
// danmaku pattern another ~700, so 800 leaves the geometry engine comfortable
// while being high enough that the budget stops clipping the backdrop.  At 320
// the near half of the scene was being dropped mid-frame, leaving a hard black
// band across the lower playfield.
#define STAGE_QUAD_BUDGET 800

#pragma pack(push, 1)
struct RawStageHeader
{
    i16 nbObjects;
    i16 nbFaces;
    i32 facesOffset;
    i32 scriptOffset;
    i32 unkC;
    char stageName[128];
    char songNames[4][128];
    char songPaths[4][128];
};

struct RawStageQuad
{
    i16 type;
    i16 byteSize;
    i16 anmScript;
    i16 vmIdx;
    u32 posX, posY, posZ;   // IEEE floats, converted on read
    u32 sizeX, sizeY;
};

struct RawStageObject
{
    i16 id;
    i8 zLevel;
    i8 flags;
    u32 posX, posY, posZ;
    u32 sizeX, sizeY, sizeZ;
    RawStageQuad firstQuad;
};

struct RawStageObjectInstance
{
    i16 id;
    i16 unk2;
    u32 posX, posY, posZ;
};

struct RawStageInstr
{
    i32 frame;
    i16 opcode;
    i16 size;
    u32 args[3];
};
#pragma pack(pop)

enum StageOpcode
{
    STDOP_CAMERA_POSITION_KEY = 0,
    STDOP_FOG,
    STDOP_CAMERA_FACING,
    STDOP_CAMERA_FACING_INTERP_LINEAR,
    STDOP_FOG_INTERP,
    STDOP_PAUSE,
};

struct Stage
{
    void *blob;
    const RawStageHeader *hdr;
    const RawStageObject **objects;
    const RawStageObjectInstance *instances;
    const RawStageInstr *script;
    const RawStageInstr *scriptCursor;
    AnmVm *quadVms;
    i32 quadCount;
    i32 objectCount;

    i32 currentStage;
    i32 timer;

    fxVec3 cameraPos;
    fxVec3 cameraFacing;
    fxVec3 facingInterpStart, facingInterpEnd;
    i32 facingInterpTime, facingInterpTimer;
    // Camera keyframes are absolute: a key at frame F *is* the position at F,
    // and the move runs from there to the next camera key's frame.  Holding the
    // two frame numbers rather than a countdown keeps that exact.
    fxVec3 posInterpStart, posInterpEnd;
    i32 posInterpStartFrame, posInterpEndFrame;

    fx fogNear, fogFar;
    u32 fogColor;
    fx fogNearStart, fogFarStart, fogNearEnd, fogFarEnd;
    u32 fogColorStart, fogColorEnd;
    i32 fogInterpTime, fogInterpTimer;

    bool paused;
    i32 messageId;
    i32 quadsDrawn;   // diagnostics: backdrop quads emitted last frame
    i32 dbgCamX, dbgCamY, dbgCamZ;      // diagnostics: camera position, whole units
    i32 dbgQx, dbgQy, dbgQz;            // diagnostics: first drawn quad, world units
    i32 dbgQw, dbgQh;

    bool Load(int stage);
    void Unload(void);
    void Update(void);
    void Draw(void);
    void Unpause(void)
    {
        paused = false;
    }
    void ShowMessage(int id)
    {
        messageId = id;
    }
    const char *StageName(void) const
    {
        return hdr ? hdr->stageName : "";
    }
    const char *SongName(void) const
    {
        return hdr ? hdr->songNames[0] : "";
    }
    // True once the stage's ECL timeline has run to its terminator.
    bool TimelineFinished(void) const;
};

extern Stage g_Stage;
