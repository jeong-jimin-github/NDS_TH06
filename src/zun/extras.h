// Music room, ending sequence, replays and the save file.
//
// These are the parts of EoSD that live outside a stage.  MIDI playback is
// deliberately not implemented -- every track streams from the converted ADPCM
// instead -- so no MIDI option is offered anywhere.
#pragma once

#include "anm.h"
#include "fx.h"

// ------------------------------------------------------------- save file ----
#define SAVE_MAGIC 0x36485453u  // 'STH6'
#define SAVE_TRACKS 17
#define SAVE_STAGES 7

struct SaveData
{
    u32 magic;
    u32 version;
    u32 highScore;
    u32 bestPerCharacter[4];
    u8 clearedWithCharacter[4];   // bit per difficulty
    u8 musicUnlocked[SAVE_TRACKS];
    u8 practiceUnlocked[SAVE_STAGES];
    u8 extraUnlocked;
    u8 pad[3];
    u32 checksum;
};

namespace save
{
void load(void);
void store(void);
SaveData &data(void);
void unlockMusic(int track);
void unlockPractice(int stage);
void noteClear(int character, int difficulty, u32 score);
bool available(void);
} // namespace save

// ------------------------------------------------------------ music room ----
struct MusicRoom
{
    void *db;
    int metadataCount;
    int tracks[SAVE_TRACKS];
    int trackCount;
    int cursor;
    int selectedTrack;
    int scroll;
    int commentPage;

    bool Load(const char *path);
    void Unload(void);
    void Enter(void);
    void Update(void);
    void Draw(void);

    const char *Title(int track) const;
    const char *Comment(int track) const;
    const char *NextCommentPage(int page, bool draw) const;
};

extern MusicRoom g_MusicRoom;

// --------------------------------------------------------------- endings ----
// The .end scripts are line-based Shift-JIS text with '@'-prefixed commands:
//   @m<path>   music        @b<path>  background image
//   @w<a> <b>  wait         @c<argb>  text colour
//   @s / @2    layout hints (ignored: they position text in the original)
// Anything else is a line of dialogue.
#define ENDING_MAX_LINES 6

struct Ending
{
    void *blob;
    long size;
    const char *cursor;
    i32 wait;
    i32 timer;
    u32 textColor;
    int backdropTex;
    int backdropCount;
    bool finished;

    char lines[ENDING_MAX_LINES][64];
    int lineCount;

    bool Start(const char *name);
    void Unload(void);
    void Update(void);
    void Draw(void);
    bool Finished(void) const
    {
        return finished;
    }
};

extern Ending g_Ending;

// --------------------------------------------------------------- replays ----
// A replay is the RNG seed plus one packed button word per frame; replaying the
// same inputs through the same deterministic simulation reproduces the run.
#define REPLAY_MAX_FRAMES (60 * 60 * 12)   // 12 minutes

struct Replay
{
    u16 *frames;
    i32 count;
    i32 playIndex;
    bool recording;
    bool playing;

    u16 seed;
    u8 character;
    u8 shotType;
    u8 difficulty;
    u8 stage;

    void StartRecording(void);
    void StopRecording(void);
    void Record(u16 buttons);
    u16 Playback(void);   // returns the button word for this frame

    bool Save(int slot);
    bool Load(int slot);
    void Free(void);
};

extern Replay g_Replay;
