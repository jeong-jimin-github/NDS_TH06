// Audio back end.
//
// Sound effects: EoSD's 26 SFX, IMA-ADPCM at 16384 Hz, all resident (about
// 225 KiB).  The DS sound hardware decodes ADPCM itself, so playback is a single
// register write per voice and costs no CPU.
//
// Music: EoSD ships BGM as 44.1 kHz stereo WAV plus a .pos file giving the loop
// start/end in samples.  Those are pre-encoded to mono ADPCM at 16 kHz and
// streamed off the card, so only a small double buffer stays in RAM.
#pragma once

#include "fx.h"

// Indices into EoSD's own g_SFXList order (SoundPlayer.cpp).
enum SfxId
{
    SFX_NONE = -1,
    SFX_PLAYER_SHOOT = 0,
    SFX_ENEMY_HIT = 1,
    SFX_PLAYER_DEATH = 2,
    SFX_BOMB_A = 3,
    SFX_BOMB_B = 4,
    SFX_ENEMY_SHOOT_0 = 5,
    SFX_ENEMY_SHOOT_1 = 6,
    SFX_ENEMY_SHOOT_2 = 7,
    SFX_MENU_OK = 8,
    SFX_MENU_CANCEL = 9,
    SFX_MENU_MOVE = 10,
    SFX_GUN = 11,
    SFX_CAT = 12,
    SFX_LASER_0 = 13,
    SFX_LASER_1 = 14,
    SFX_ENEMY_DEATH = 15,
    SFX_BOSS_DEATH = 16,
    SFX_DAMAGE = 17,
    SFX_ITEM = 18,
    SFX_KIRA_0 = 19,
    SFX_KIRA_1 = 20,
    SFX_KIRA_2 = 21,
    SFX_EXTEND = 22,
    SFX_TIMEOUT = 23,
    SFX_GRAZE = 24,
    SFX_POWERUP = 25,
    SFX_COUNT = 26,
};

namespace snd
{

bool init(const char *sfxPath);

// EoSD queues at most three effects per frame and plays them on the frame
// boundary; that behaviour is kept so repeated triggers do not stack into a
// clipping mess.
void queue(SfxId id);
void flush(void);

void playBgm(int track, bool loop);
bool hasBgm(int track);
void stopBgm(void);

// Must be called exactly once per video frame; refills the streaming ring buffer.
void bgmTick(void);

void setMuted(bool muted);
bool muted(void);

u32 sfxBytesResident(void);
u32 bgmBytesResident(void);
int bgmTrack(void);

} // namespace snd
