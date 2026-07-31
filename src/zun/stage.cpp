#include "stage.h"

#include "anmidx.h"
#include "enemy.h"
#include "gamestate.h"
#include "platform/gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Stage g_Stage;

static void *readWholeFile(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc(size);
    if (buf && fread(buf, 1, size, f) != (size_t)size)
    {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}

void Stage::Unload(void)
{
    if (blob)
    {
        free(blob);
        blob = NULL;
    }
    if (objects)
    {
        free((void *)objects);
        objects = NULL;
    }
    if (quadVms)
    {
        free(quadVms);
        quadVms = NULL;
    }
    hdr = NULL;
    quadCount = 0;
    objectCount = 0;
}

bool Stage::Load(int stage)
{
    Unload();
    currentStage = stage;
    timer = 0;
    paused = false;
    messageId = -1;

    char name[24];
    snprintf(name, sizeof(name), "stg%dbg", stage);
    if (!g_AnmManager.LoadAnm(ANM_FILE_STAGEBG, name, ANM_OFFSET_STAGEBG))
    {
        return false;
    }

    char path[64];
    snprintf(path, sizeof(path), "nitro:/std/stage%d.std", stage);
    blob = readWholeFile(path);
    if (!blob)
    {
        return false;
    }
    hdr = (const RawStageHeader *)blob;
    objectCount = hdr->nbObjects;
    quadCount = hdr->nbFaces;
    if (objectCount <= 0 || objectCount > 1024 || quadCount <= 0 || quadCount > STAGE_MAX_QUAD_VMS)
    {
        Unload();
        return false;
    }

    instances = (const RawStageObjectInstance *)((const u8 *)blob + hdr->facesOffset);
    script = (const RawStageInstr *)((const u8 *)blob + hdr->scriptOffset);
    scriptCursor = script;

    const u32 *objectOffsets = (const u32 *)((const u8 *)blob + sizeof(RawStageHeader));
    objects = (const RawStageObject **)malloc(sizeof(void *) * objectCount);
    quadVms = (AnmVm *)malloc(sizeof(AnmVm) * quadCount);
    if (!objects || !quadVms)
    {
        Unload();
        return false;
    }
    memset(quadVms, 0, sizeof(AnmVm) * quadCount);

    int vmIdx = 0;
    for (int i = 0; i < objectCount; i++)
    {
        objects[i] = (const RawStageObject *)((const u8 *)blob + objectOffsets[i]);
        const RawStageQuad *q = &objects[i]->firstQuad;
        while (q->type >= 0 && vmIdx < quadCount)
        {
            g_AnmManager.ExecuteAnmIdx(&quadVms[vmIdx], ANM_OFFSET_STAGEBG + q->anmScript);
            // vmIdx is stored back into the (mutable) file image so drawing can
            // find each quad's VM, exactly as upstream does.
            ((RawStageQuad *)q)->vmIdx = (i16)vmIdx;
            vmIdx++;
            q = (const RawStageQuad *)((const u8 *)q + q->byteSize);
        }
    }

    cameraPos = fxVec3(fx(0), fx(0), fx(0));
    cameraFacing = fxVec3(fx(0), fx(0), fx(1));
    facingInterpTime = 0;
    posInterpStart = posInterpEnd = cameraPos;
    posInterpStartFrame = posInterpEndFrame = 0;
    fogInterpTime = 0;
    fogNear = fx(100);
    fogFar = fx(800);
    fogColor = 0xFF000000;
    return true;
}

bool Stage::TimelineFinished(void) const
{
    return g_EnemyManager.TimelineFinished();
}

void Stage::Update(void)
{
    if (!hdr)
    {
        return;
    }
    // ---- script ------------------------------------------------------------
    // Mirrors Stage::OnUpdate: every opcode except the camera key is consumed
    // immediately and the loop carries on, while a camera key ends the frame's
    // script processing -- at most one key is taken per frame.
    if (!paused && scriptCursor)
    {
        while (scriptCursor->frame >= 0 && scriptCursor->frame <= timer)
        {
            const u32 *a = scriptCursor->args;
            switch (scriptCursor->opcode)
            {
            case STDOP_CAMERA_POSITION_KEY:
            {
                // A key holds the camera's position *at* its own frame, and the
                // move runs from there to the next camera key -- which is not
                // necessarily the next instruction: stage 1 has a facing and a
                // fog opcode sharing frame 1600 with one.  Taking the following
                // instruction instead gave a zero-length move there, and left the
                // camera a whole keyframe behind everywhere else, which parked
                // the whole backdrop outside the frustum.
                fxVec3 here(fxFromIeee(a[0]), fxFromIeee(a[1]), fxFromIeee(a[2]));
                cameraPos = here;
                posInterpStart = here;
                posInterpStartFrame = scriptCursor->frame;

                const RawStageInstr *next = scriptCursor + 1;
                while (next->frame >= 0 && next->opcode != STDOP_CAMERA_POSITION_KEY)
                {
                    next++;
                }
                if (next->frame > scriptCursor->frame)
                {
                    posInterpEndFrame = next->frame;
                    posInterpEnd = fxVec3(fxFromIeee(next->args[0]), fxFromIeee(next->args[1]),
                                          fxFromIeee(next->args[2]));
                }
                else
                {
                    // Last key: hold position.
                    posInterpEndFrame = scriptCursor->frame;
                    posInterpEnd = here;
                }
                scriptCursor++;
                goto scriptDone;
            }

            case STDOP_FOG:
                fogColor = a[0];
                fogNear = fxFromIeee(a[1]);
                fogFar = fxFromIeee(a[2]);
                break;

            case STDOP_CAMERA_FACING:
                cameraFacing = fxVec3(fxFromIeee(a[0]), fxFromIeee(a[1]), fxFromIeee(a[2]));
                facingInterpTime = 0;
                break;

            case STDOP_CAMERA_FACING_INTERP_LINEAR:
                facingInterpStart = cameraFacing;
                facingInterpEnd = fxVec3(fxFromIeee(a[1]), fxFromIeee(a[2]), fx(0));
                facingInterpTime = (i32)a[0];
                facingInterpTimer = 0;
                break;

            case STDOP_FOG_INTERP:
                fogColorStart = fogColor;
                fogNearStart = fogNear;
                fogFarStart = fogFar;
                fogColorEnd = a[0];
                fogNearEnd = fxFromIeee(a[1]);
                fogFarEnd = fxFromIeee(a[2]);
                fogInterpTime = 60;
                fogInterpTimer = 0;
                break;

            case STDOP_PAUSE:
                paused = true;
                break;
            default:
                break;
            }
            // STD instructions are a fixed-size array (the original indexes it
            // with instructionIndex); the `size` field is the argument size, not
            // the stride, and advancing by it lands mid-instruction.
            scriptCursor++;
            if (paused)
            {
                break;
            }
        }
    }

scriptDone:
    // ---- interpolators -----------------------------------------------------
    // The camera runs off absolute script time, so a key that is picked up a
    // frame late still lands on the right position.
    if (posInterpEndFrame > posInterpStartFrame)
    {
        fx t = fx(timer - posInterpStartFrame) / fx(posInterpEndFrame - posInterpStartFrame);
        if (t > fx(1))
        {
            t = fx(1);
        }
        else if (t < fx(0))
        {
            t = fx(0);
        }
        cameraPos.x = posInterpStart.x + (posInterpEnd.x - posInterpStart.x) * t;
        cameraPos.y = posInterpStart.y + (posInterpEnd.y - posInterpStart.y) * t;
        cameraPos.z = posInterpStart.z + (posInterpEnd.z - posInterpStart.z) * t;
    }
    if (facingInterpTime > 0)
    {
        facingInterpTimer++;
        fx t = fx(facingInterpTimer) / fx(facingInterpTime);
        if (t > fx(1))
        {
            t = fx(1);
        }
        cameraFacing.x = facingInterpStart.x + (facingInterpEnd.x - facingInterpStart.x) * t;
        cameraFacing.y = facingInterpStart.y + (facingInterpEnd.y - facingInterpStart.y) * t;
        if (facingInterpTimer >= facingInterpTime)
        {
            facingInterpTime = 0;
        }
    }
    if (fogInterpTime > 0)
    {
        fogInterpTimer++;
        fx t = fx(fogInterpTimer) / fx(fogInterpTime);
        if (t > fx(1))
        {
            t = fx(1);
        }
        fogNear = fogNearStart + (fogNearEnd - fogNearStart) * t;
        fogFar = fogFarStart + (fogFarEnd - fogFarStart) * t;
        if (fogInterpTimer >= fogInterpTime)
        {
            fogInterpTime = 0;
            fogColor = fogColorEnd;
        }
    }

    for (int i = 0; i < quadCount; i++)
    {
        g_AnmManager.ExecuteScript(&quadVms[i]);
    }

    // Script time advances after the frame's instructions, so a key at frame F
    // is evaluated on frame F rather than F+1 (Stage::OnUpdate ticks last too).
    if (!paused)
    {
        timer++;
    }
}

void Stage::Draw(void)
{
    if (!hdr)
    {
        return;
    }

    // The sky.  EoSD clears the playfield to the STD fog colour and then relies
    // on D3D fog to blend distant geometry into it; the DS has neither, so the
    // colour is painted as a quad behind everything instead.  Without it the
    // playfield is pure black wherever no backdrop geometry has scrolled in yet,
    // which is most of the first few hundred frames of every stage.
    //
    // z is in the playfield's orthographic space, where a *larger* z is nearer
    // (libnds' glOrthof32 negates the axis).  -7 puts the quad at depth 0.94,
    // behind both the 2D sprites (z >= 0, depth <= 0.5) and the perspective
    // backdrop, whose nearest geometry lands around 0.86.
    gfx::drawRect(fx(GAME_REGION_LEFT), fx(GAME_REGION_TOP), fx(GAME_REGION_LEFT + GAME_REGION_WIDTH),
                  fx(GAME_REGION_TOP + GAME_REGION_HEIGHT), fx(-7), fogColor | 0xFF000000, gfx::BLEND_NORMAL);

    gfx::begin3D(fogNear, fogFar, fogColor);

    // EoSD keeps the eye fixed and translates the world by the stage camera
    // position (Stage::RenderObjects), with y negated because the game's screen
    // space grows downward while the 3D world grows upward.  Every quad is
    // type 0: a flat rectangle facing the camera.
    //
    // The DS retains 2048 polygons per frame and the playfield sprites need most
    // of that, so the backdrop gets a hard budget.
    int quadBudget = STAGE_QUAD_BUDGET;
    quadsDrawn = 0;
    dbgCamX = cameraPos.x.toInt();
    dbgCamY = cameraPos.y.toInt();
    dbgCamZ = cameraPos.z.toInt();

    for (const RawStageObjectInstance *inst = instances; inst->id >= 0 && quadBudget > 0; inst++)
    {
        if (inst->id >= objectCount)
        {
            continue;
        }
        const RawStageObject *obj = objects[inst->id];
        fxVec3 objPos(fxFromIeee(obj->posX), fxFromIeee(obj->posY), fxFromIeee(obj->posZ));
        fxVec3 instPos(fxFromIeee(inst->posX), fxFromIeee(inst->posY), fxFromIeee(inst->posZ));
        fxVec3 objSize(fxFromIeee(obj->sizeX), fxFromIeee(obj->sizeY), fxFromIeee(obj->sizeZ));

        // Cull in view space.  The eye is fixed at (192, -224, -836) and the
        // world is translated by the camera position, so an object's view depth
        // is its translated z plus the camera distance.  Stage 1 scrolls along
        // y (instances span y -3700..-116), so the vertical extent is what
        // actually rejects most of the file.
        const fx kEyeZ = fx(-836.13f);
        const fx kEyeX = fx(GAME_REGION_WIDTH / 2);
        const fx kEyeY = fx(-(GAME_REGION_HEIGHT / 2));

        fx tz = objPos.z + instPos.z - cameraPos.z;
        fx depthNear = tz - kEyeZ;
        fx depthFar = depthNear + objSize.z;
        if (depthFar < fx(100) || depthNear > fogFar + fx(1000))
        {
            continue;
        }
        // Half-extent the frustum covers at this depth: tan(15 deg) = 0.2679
        // vertically, and the same scaled by the aspect horizontally.
        fx reach = depthFar * fx(0.268f) + fx(64);
        fx wy = -(objPos.y + instPos.y - cameraPos.y);
        if (wy - objSize.y > kEyeY + reach || wy + objSize.y < kEyeY - reach)
        {
            continue;
        }
        fx wx = objPos.x + instPos.x - cameraPos.x;
        fx reachX = reach * fx(GAME_REGION_WIDTH) / fx(GAME_REGION_HEIGHT);
        if (wx > kEyeX + reachX + objSize.x || wx + objSize.x < kEyeX - reachX)
        {
            continue;
        }

        const RawStageQuad *q = &obj->firstQuad;
        while (q->type >= 0 && quadBudget > 0)
        {
            const AnmVm *vm = &quadVms[q->vmIdx];
            const AnmSprite *sp = vm->sprite;
            if (!sp || sp->tex < 0)
            {
                q = (const RawStageQuad *)((const u8 *)q + q->byteSize);
                continue;
            }
            fx px = fxFromIeee(q->posX) + instPos.x - cameraPos.x;
            fx py = fxFromIeee(q->posY) + instPos.y - cameraPos.y;
            fx pz = fxFromIeee(q->posZ) + instPos.z - cameraPos.z;

            // Quad size is a *scale*, not a replacement extent: the original
            // computes scaleX = size.x / sprite->widthPx and leaves the VM's own
            // scale in place when the size is zero.  Dropping the VM scale drew
            // every tile at 1x, which is what left gaps between them.
            fx sx = vm->scaleX;
            fx sy = vm->scaleY;
            if (q->sizeX != 0 && sp->srcW > 0)
            {
                sx = fxFromIeee(q->sizeX) / fx(sp->srcW);
            }
            if (q->sizeY != 0 && sp->srcH > 0)
            {
                sy = fxFromIeee(q->sizeY) / fx(sp->srcH);
            }
            fx qw = fx(sp->srcW) * sx;
            fx qh = fx(sp->srcH) * sy;
            fx hw = qw / fx(2);
            fx hh = qh / fx(2);

            // y is negated going into world space.
            fx wy = -py;
            fxVec3 c[4] = {fxVec3(px - hw, wy + hh, pz), fxVec3(px + hw, wy + hh, pz),
                           fxVec3(px + hw, wy - hh, pz), fxVec3(px - hw, wy - hh, pz)};

            if (quadsDrawn == 0)
            {
                dbgQx = px.toInt();
                dbgQy = wy.toInt();
                dbgQz = pz.toInt();
                dbgQw = qw.toInt();
                dbgQh = qh.toInt();
            }
            gfx::drawQuad3D(sp->tex, c, sp->u, sp->v, sp->tw, sp->th, vm->color,
                            (vm->flags & AnmVmFlag_BlendAdditive) ? gfx::BLEND_ADDITIVE : gfx::BLEND_NORMAL);
            quadBudget--;
            quadsDrawn++;
            q = (const RawStageQuad *)((const u8 *)q + q->byteSize);
        }
    }

    gfx::end3D();
}
