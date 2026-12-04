#include "sound.h"

#include <malloc.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace snd
{

namespace
{

#pragma pack(push, 1)
struct SfxIndex
{
    u32 offset;
    u32 length;
    u32 rate;
};

struct AdpHeader
{
    char magic[4];
    u32 rate;
    u32 samples;
    u32 loopStart;
    u32 loopEnd;
};
#pragma pack(pop)

u8 *s_sfxBlob;
u32 s_sfxSize;
const SfxIndex *s_index;
int s_sfxCount;

// EoSD's SoundPlayer keeps a 3-slot per-frame queue; mirroring it keeps the
// voice count bounded and reproduces the original's "same sound once per frame".
SfxId s_queued[3];
int s_queueLen;

constexpr int SFX_VOLUME = 96;
// The PC mixer attenuates the normal player shot by 15 dB. Apply that
// gain to the DS channel volume (96 * 10^(-15/20), rounded).
constexpr int PLAYER_SHOOT_VOLUME = 17;

bool s_muted;
int s_bgmChannel = -1;
u8 *s_bgmBlob;

} // namespace

bool init(const char *sfxPath)
{
    soundEnable();

    FILE *f = fopen(sfxPath, "rb");
    if (!f)
    {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    s_sfxBlob = (u8 *)malloc(size);
    if (!s_sfxBlob)
    {
        fclose(f);
        return false;
    }
    size_t got = fread(s_sfxBlob, 1, size, f);
    fclose(f);
    if (got != (size_t)size)
    {
        free(s_sfxBlob);
        s_sfxBlob = NULL;
        return false;
    }
    s_sfxSize = (u32)size;

    s_sfxCount = *(const u16 *)s_sfxBlob;
    s_index = (const SfxIndex *)(s_sfxBlob + 4);
    if (s_sfxCount <= 0 || s_sfxCount > 64)
    {
        return false;
    }
    return true;
}

void queue(SfxId id)
{
    if (id < 0 || id >= s_sfxCount || s_muted)
    {
        return;
    }
    for (int i = 0; i < s_queueLen; i++)
    {
        if (s_queued[i] == id)
        {
            return; // already scheduled this frame
        }
    }
    if (s_queueLen < 3)
    {
        s_queued[s_queueLen++] = id;
    }
}

void flush(void)
{
    for (int i = 0; i < s_queueLen; i++)
    {
        const SfxId id = s_queued[i];
        const SfxIndex *e = &s_index[id];
        const int volume = id == SFX_PLAYER_SHOOT ? PLAYER_SHOOT_VOLUME : SFX_VOLUME;
        soundPlaySample(s_sfxBlob + e->offset, SoundFormat_ADPCM, e->length, e->rate, volume, 64, false, 0);
    }
    s_queueLen = 0;
}

// ------------------------------------------------------------- BGM stream ----
//
// Tracks run 55-165 s, i.e. 430 KiB to 1.25 MiB of ADPCM, far too much to hold in
// 4 MiB of RAM, so they stream off the card.  A looping PCM16 ring buffer is
// handed to the sound hardware once and refilled from the ARM9 each frame.
//
// The hardware gives no way to read a channel's play position, but it does not
// need to: the sound timer and the LCD both divide the same 33.513982 MHz clock,
// so the samples-per-frame ratio is an exact rational.  For a requested 16000 Hz
// libnds programs timer 1048, giving 16756991/1048 Hz, and a video frame is
// 355*263*6 = 560190 master cycles:
//
//     samples/frame = (16756991/1048) / (33513982/560190) = 560190 / 2096
//
// Accumulating that fraction exactly means the write cursor never drifts from the
// read cursor, with no feedback from the hardware at all.
namespace
{

const int BGM_RATE = 16000;
const int BGM_RING_SAMPLES = 8192;               // 16 KiB, 0.51 s at 16 kHz
const int BGM_LEAD_SAMPLES = 4096;               // keep this far ahead of playback
const int BGM_FILE_BUF = 4096;                   // ADPCM bytes read per top-up
const u32 BGM_FRAME_NUM = 560190;                // samples/frame numerator
const u32 BGM_FRAME_DEN = 2096;                  // samples/frame denominator
const int BGM_LOOP_WARMUP = 2048;                // ADPCM predictor re-convergence
// Channel volume is 0..127.  The music was running at 80 (-4 dB) against sound
// effects at 96, which on the DS's speakers left it barely audible under the
// gunfire; the tracks are peak-normalised by the converter, so the channel can
// sit at full scale.
const int BGM_VOLUME = 127;

const s16 kStepTable[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const s8 kIndexTable[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

s16 *s_ring;
FILE *s_bgmFile;
AdpHeader s_bgmHdr;
u8 *s_fileBuf;
u32 s_fileBufLen;
u32 s_fileBufPos;

s32 s_pred;
s32 s_adpIndex;
u32 s_srcSample;     // next source sample the decoder will produce
u32 s_writeCursor;   // absolute ring write position, in samples
u32 s_playCursor;    // absolute ring read position estimate, in samples
u32 s_frameAcc;      // fraction accumulator for samples/frame
bool s_loop;
int s_track = -1;
bool s_streaming;

FILE *openBgm(int track, AdpHeader &header)
{
    char path[48];
    snprintf(path, sizeof(path), "nitro:/bgm/th06_%02d.adp", track);
    FILE *file = fopen(path, "rb");
    if (!file)
    {
        return NULL;
    }
    if (fread(&header, 1, sizeof(header), file) != sizeof(header) || memcmp(header.magic, "ADP1", 4) != 0 ||
        header.rate != BGM_RATE || header.samples == 0 || header.loopEnd > header.samples ||
        (header.loopEnd > 0 && header.loopStart >= header.loopEnd) ||
        fseek(file, 0, SEEK_END) != 0 || ftell(file) < (long)(sizeof(header) + (header.samples + 1ull) / 2))
    {
        fclose(file);
        return NULL;
    }
    return file;
}

bool refillFileBuf(void)
{
    if (!s_bgmFile)
    {
        return false;
    }
    s_fileBufLen = (u32)fread(s_fileBuf, 1, BGM_FILE_BUF, s_bgmFile);
    s_fileBufPos = 0;
    return s_fileBufLen > 0;
}

// Two samples per byte, low nibble first.  The half/cur pair is part of the
// decoder position, so seekSample() has to clear it along with the predictor.
int s_nibbleHalf;
u8 s_nibbleCur;

inline int nextNibble(void)
{
    if (s_nibbleHalf == 0)
    {
        if (s_fileBufPos >= s_fileBufLen && !refillFileBuf())
        {
            return -1;
        }
        s_nibbleCur = s_fileBuf[s_fileBufPos++];
        s_nibbleHalf = 1;
        return s_nibbleCur & 0x0F;
    }
    s_nibbleHalf = 0;
    return s_nibbleCur >> 4;
}

inline s16 decodeSample(int code)
{
    int step = kStepTable[s_adpIndex];
    int delta = code & 7;
    int diff = step >> 3;
    if (delta & 4)
    {
        diff += step;
    }
    if (delta & 2)
    {
        diff += step >> 1;
    }
    if (delta & 1)
    {
        diff += step >> 2;
    }
    s_pred += (code & 8) ? -diff : diff;
    if (s_pred > 32767)
    {
        s_pred = 32767;
    }
    else if (s_pred < -32768)
    {
        s_pred = -32768;
    }
    s_adpIndex += kIndexTable[delta];
    if (s_adpIndex < 0)
    {
        s_adpIndex = 0;
    }
    else if (s_adpIndex > 88)
    {
        s_adpIndex = 88;
    }
    return (s16)s_pred;
}

// Reposition the decoder to an arbitrary source sample.  IMA-ADPCM has no
// per-block state, so the predictor is re-converged by decoding a short run-up
// and throwing it away -- cheaper and simpler than storing state in the file.
void seekSample(u32 sample, bool warmUp)
{
    u32 start = sample;
    int warm = 0;
    if (warmUp && sample > (u32)BGM_LOOP_WARMUP)
    {
        start = sample - BGM_LOOP_WARMUP;
        warm = BGM_LOOP_WARMUP;
    }
    start &= ~1u; // land on a byte boundary
    fseek(s_bgmFile, (long)(sizeof(AdpHeader) + start / 2), SEEK_SET);
    s_fileBufLen = s_fileBufPos = 0;
    s_nibbleHalf = 0;
    s_pred = 0;
    s_adpIndex = 0;
    s_srcSample = start;
    for (int i = 0; i < warm; i++)
    {
        int code = nextNibble();
        if (code < 0)
        {
            break;
        }
        decodeSample(code);
        s_srcSample++;
    }
}

void fillRing(u32 upTo)
{
    if (!s_ring || !s_bgmFile)
    {
        return;
    }
    while (s_writeCursor < upTo)
    {
        if (s_loop && s_bgmHdr.loopEnd > 0 && s_srcSample >= s_bgmHdr.loopEnd)
        {
            seekSample(s_bgmHdr.loopStart, true);
        }
        int code = nextNibble();
        if (code < 0)
        {
            if (s_loop)
            {
                seekSample(s_bgmHdr.loopStart, true);
                code = nextNibble();
            }
            if (code < 0)
            {
                // Pad the rest with silence if the stream cannot be read.
                while (s_writeCursor < upTo)
                {
                    s_ring[s_writeCursor % BGM_RING_SAMPLES] = 0;
                    s_writeCursor++;
                }
                break;
            }
        }
        s_ring[s_writeCursor % BGM_RING_SAMPLES] = decodeSample(code);
        s_srcSample++;
        s_writeCursor++;
    }
    DC_FlushRange(s_ring, BGM_RING_SAMPLES * sizeof(s16));
}

} // namespace

bool hasBgm(int track)
{
    AdpHeader header;
    FILE *file = openBgm(track, header);
    if (!file)
    {
        return false;
    }
    fclose(file);
    return true;
}

void playBgm(int track, bool loop)
{
    stopBgm();
    if (s_muted)
    {
        return;
    }

    s_bgmFile = openBgm(track, s_bgmHdr);
    if (!s_bgmFile)
    {
        return;
    }

    if (!s_ring)
    {
        s_ring = (s16 *)memalign(32, BGM_RING_SAMPLES * sizeof(s16));
    }
    if (!s_fileBuf)
    {
        s_fileBuf = (u8 *)malloc(BGM_FILE_BUF);
    }
    if (!s_ring || !s_fileBuf)
    {
        stopBgm();
        return;
    }

    s_loop = loop;
    s_track = track;
    s_writeCursor = 0;
    s_playCursor = 0;
    s_frameAcc = 0;
    seekSample(0, false);
    memset(s_ring, 0, BGM_RING_SAMPLES * sizeof(s16));
    fillRing(BGM_RING_SAMPLES);

    s_bgmChannel =
        soundPlaySample(s_ring, SoundFormat_16Bit, BGM_RING_SAMPLES * sizeof(s16), BGM_RATE, BGM_VOLUME, 64, true, 0);
    s_streaming = s_bgmChannel >= 0;
    if (!s_streaming)
    {
        stopBgm();
    }
}

void bgmTick(void)
{
    if (!s_streaming)
    {
        return;
    }
    s_frameAcc += BGM_FRAME_NUM;
    s_playCursor += s_frameAcc / BGM_FRAME_DEN;
    s_frameAcc %= BGM_FRAME_DEN;
    fillRing(s_playCursor + BGM_LEAD_SAMPLES);
}

void stopBgm(void)
{
    if (s_bgmChannel >= 0)
    {
        soundKill(s_bgmChannel);
        s_bgmChannel = -1;
    }
    s_streaming = false;
    s_track = -1;
    if (s_bgmFile)
    {
        fclose(s_bgmFile);
        s_bgmFile = NULL;
    }
    if (s_bgmBlob)
    {
        free(s_bgmBlob);
        s_bgmBlob = NULL;
    }
}

void setMuted(bool m)
{
    s_muted = m;
    if (m)
    {
        stopBgm();
        s_queueLen = 0;
    }
}

bool muted(void)
{
    return s_muted;
}

u32 sfxBytesResident(void)
{
    return s_sfxSize;
}

u32 bgmBytesResident(void)
{
    return (s_ring ? BGM_RING_SAMPLES * sizeof(s16) : 0) + (s_fileBuf ? BGM_FILE_BUF : 0);
}

int bgmTrack(void)
{
    return s_track;
}

} // namespace snd
