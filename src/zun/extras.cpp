#include "extras.h"

#include "ascii.h"
#include "gamestate.h"
#include "msgfont.h"
#include "platform/gfx.h"
#include "platform/input.h"
#include "platform/sound.h"

#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

MusicRoom g_MusicRoom;
Ending g_Ending;
Replay g_Replay;

// ============================================================== save file ====
namespace save
{

namespace
{
SaveData s_data;
bool s_fatReady;
bool s_checked;

// The save lives on the card's own filesystem; nitroFS is read-only.
const char *kPath = "/th06ds.sav";

u32 computeChecksum(const SaveData *d)
{
    const u8 *p = (const u8 *)d;
    u32 sum = 0x1234;
    for (size_t i = 0; i < offsetof(SaveData, checksum); i++)
    {
        sum = (sum << 1 | sum >> 31) ^ p[i];
    }
    return sum;
}
} // namespace

bool available(void)
{
    return s_fatReady;
}

SaveData &data(void)
{
    return s_data;
}

void load(void)
{
    memset(&s_data, 0, sizeof(s_data));
    s_data.magic = SAVE_MAGIC;
    s_data.version = 1;
    s_data.highScore = 100000;
    // Track 1 (the title theme) and stage 1 are always available.
    s_data.musicUnlocked[0] = 1;
    s_data.practiceUnlocked[0] = 1;

    if (!s_checked)
    {
        s_checked = true;
        s_fatReady = fatInitDefault();
    }
    if (!s_fatReady)
    {
        return;
    }

    FILE *f = fopen(kPath, "rb");
    if (!f)
    {
        return;
    }
    SaveData tmp;
    size_t got = fread(&tmp, 1, sizeof(tmp), f);
    fclose(f);
    if (got == sizeof(tmp) && tmp.magic == SAVE_MAGIC && tmp.version == s_data.version &&
        tmp.checksum == computeChecksum(&tmp))
    {
        s_data = tmp;
    }
}

void store(void)
{
    if (!s_fatReady)
    {
        return;
    }
    s_data.checksum = computeChecksum(&s_data);
    FILE *f = fopen(kPath, "wb");
    if (!f)
    {
        return;
    }
    fwrite(&s_data, 1, sizeof(s_data), f);
    fclose(f);
}

void unlockMusic(int track)
{
    if (track >= 1 && track <= SAVE_TRACKS && !s_data.musicUnlocked[track - 1])
    {
        s_data.musicUnlocked[track - 1] = 1;
        store();
    }
}

void unlockPractice(int stage)
{
    if (stage >= 1 && stage <= SAVE_STAGES && !s_data.practiceUnlocked[stage - 1])
    {
        s_data.practiceUnlocked[stage - 1] = 1;
        store();
    }
}

void noteClear(int character, int difficulty, u32 score)
{
    if (character >= 0 && character < 4)
    {
        if (score > s_data.bestPerCharacter[character])
        {
            s_data.bestPerCharacter[character] = score;
        }
        if (difficulty >= 0 && difficulty < 8)
        {
            s_data.clearedWithCharacter[character] |= (u8)(1 << difficulty);
        }
    }
    if (score > s_data.highScore)
    {
        s_data.highScore = score;
    }
    s_data.extraUnlocked = 1;
    store();
}

} // namespace save

// ============================================================= music room ====
namespace
{
#pragma pack(push, 1)
struct MusicDbHeader
{
    char magic[4];
    u16 count;
    u16 pad;
};
struct MusicDbEntry
{
    u32 titleOff;
    u32 commentOff;
};
#pragma pack(pop)

#define MUSIC_Z fx(3.0f)
constexpr int MUSIC_LIST_ROWS = 8;
constexpr int MUSIC_TITLE_COLUMNS = 30;
constexpr int MUSIC_COMMENT_ROWS = 3;
constexpr int MUSIC_COMMENT_COLUMNS = 46;

bool validMusicString(const void *db, size_t size, size_t tableEnd, u32 offset)
{
    return offset >= tableEnd && offset < size && memchr((const char *)db + offset, '\0', size - offset);
}

void drawMusicLabel(const char *text, int x, int y, int size, u32 color)
{
    if (msgfont::ready())
    {
        msgfont::draw(text, fx(x), fx(y), MUSIC_Z, fx(size), color);
    }
    else
    {
        const fxVec3 pos(fx(x), fx(y), MUSIC_Z);
        g_Ascii.SetColor(color);
        g_Ascii.SetScale(fx(1), fx(size) / fx(ASCII_LINE_H));
        g_Ascii.AddString(&pos, text);
        g_Ascii.SetScale(fx(1), fx(1));
        g_Ascii.SetColor(0xFFFFFFFF);
    }
}
} // namespace

bool MusicRoom::Load(const char *path)
{
    Unload();
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        return false;
    }
    long size = ftell(f);
    if (size < (long)sizeof(MusicDbHeader) || fseek(f, 0, SEEK_SET) != 0)
    {
        fclose(f);
        return false;
    }
    db = malloc(size);
    if (!db || fread(db, 1, size, f) != (size_t)size)
    {
        free(db);
        db = NULL;
        fclose(f);
        return false;
    }
    fclose(f);
    const MusicDbHeader *h = (const MusicDbHeader *)db;
    const size_t tableEnd = sizeof(*h) + h->count * sizeof(MusicDbEntry);
    if (memcmp(h->magic, "MDB1", 4) != 0 || h->count > SAVE_TRACKS || tableEnd > (size_t)size)
    {
        Unload();
        return false;
    }
    const MusicDbEntry *entries = (const MusicDbEntry *)((const u8 *)db + sizeof(*h));
    for (int i = 0; i < h->count; ++i)
    {
        if (!validMusicString(db, size, tableEnd, entries[i].titleOff) ||
            !validMusicString(db, size, tableEnd, entries[i].commentOff))
        {
            Unload();
            return false;
        }
    }
    metadataCount = h->count;
    return true;
}

void MusicRoom::Unload(void)
{
    if (db)
    {
        free(db);
        db = NULL;
    }
    metadataCount = 0;
}

void MusicRoom::Enter(void)
{
    trackCount = 0;
    for (int track = 1; track <= SAVE_TRACKS; ++track)
    {
        if (snd::hasBgm(track))
        {
            tracks[trackCount++] = track;
        }
    }
    cursor = 0;
    scroll = 0;
    selectedTrack = trackCount > 0 ? tracks[0] : -1;
    commentPage = 0;
}

const char *MusicRoom::Title(int track) const
{
    if (track < 1 || track > metadataCount)
    {
        return "";
    }
    const MusicDbEntry *e = (const MusicDbEntry *)((const u8 *)db + sizeof(MusicDbHeader));
    return (const char *)db + e[track - 1].titleOff;
}

const char *MusicRoom::Comment(int track) const
{
    if (track < 1 || track > metadataCount)
    {
        return "";
    }
    const MusicDbEntry *e = (const MusicDbEntry *)((const u8 *)db + sizeof(MusicDbHeader));
    return (const char *)db + e[track - 1].commentOff;
}

const char *MusicRoom::NextCommentPage(int page, bool draw) const
{
    const char *text = Comment(selectedTrack);
    char line[MUSIC_COMMENT_COLUMNS + 1];
    for (int row = 0; *text && row < (page + 1) * MUSIC_COMMENT_ROWS; ++row)
    {
        text = msgfont::wrapLine(text, line, MUSIC_COMMENT_COLUMNS);
        if (draw && row >= page * MUSIC_COMMENT_ROWS)
        {
            const int y = 359 + (row % MUSIC_COMMENT_ROWS) * 25;
            msgfont::draw(line, fx(40), fx(y), MUSIC_Z, fx(24), 0xFFC0C0C0);
        }
    }
    return text;
}

void MusicRoom::Update(void)
{
    if (trackCount == 0)
    {
        return;
    }
    if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
    {
        cursor = (cursor + trackCount - 1) % trackCount;
        snd::queue(SFX_MENU_MOVE);
    }
    if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
    {
        cursor = (cursor + 1) % trackCount;
        snd::queue(SFX_MENU_MOVE);
    }
    if (cursor < scroll)
    {
        scroll = cursor;
    }
    if (cursor >= scroll + MUSIC_LIST_ROWS)
    {
        scroll = cursor - MUSIC_LIST_ROWS + 1;
    }

    if (WAS_PRESSED(TH_BUTTON_LEFT) && commentPage > 0)
    {
        --commentPage;
    }
    if (WAS_PRESSED(TH_BUTTON_RIGHT) && *NextCommentPage(commentPage, false))
    {
        ++commentPage;
    }
    if (WAS_PRESSED(TH_BUTTON_SHOOT) || WAS_PRESSED(TH_BUTTON_ENTER))
    {
        selectedTrack = tracks[cursor];
        commentPage = 0;
        snd::playBgm(selectedTrack, true);
        snd::queue(snd::bgmTrack() == selectedTrack ? SFX_MENU_OK : SFX_MENU_CANCEL);
    }
}

void MusicRoom::Draw(void)
{
    gfx::drawRect(fx(0), fx(0), fx(GAME_W), fx(GAME_H), MUSIC_Z - fx(0.25f), 0xFF160D1E, gfx::BLEND_NORMAL);
    gfx::drawRect(fx(24), fx(66), fx(616), fx(321), MUSIC_Z - fx(0.125f), 0xFF251730, gfx::BLEND_NORMAL);
    gfx::drawRect(fx(24), fx(331), fx(616), fx(439), MUSIC_Z - fx(0.125f), 0xFF251730, gfx::BLEND_NORMAL);

    drawMusicLabel("MUSIC ROOM", 40, 26, 32, 0xFFFFE080);
    if (trackCount == 0)
    {
        drawMusicLabel("NO MUSIC IN THIS ROM", 40, 92, 28, 0xFFC0C0C0);
        drawMusicLabel("B: BACK", 40, 451, 24, 0xFFC0C0C0);
        return;
    }

    const int activeTrack = snd::bgmTrack();
    for (int i = scroll; i < trackCount && i < scroll + MUSIC_LIST_ROWS; ++i)
    {
        const int track = tracks[i];
        const int y = 73 + (i - scroll) * 30;
        const u32 color = i == cursor ? 0xFFFFE080 : 0xFFC0C0C0;
        char label[32];
        snprintf(label, sizeof(label), "%c %02d", i == cursor ? '>' : ' ', track);
        drawMusicLabel(label, 40, y, 26, color);

        const char *title = Title(track);
        if (msgfont::ready() && *title)
        {
            char line[MUSIC_TITLE_COLUMNS + 1];
            msgfont::wrapLine(title, line, MUSIC_TITLE_COLUMNS);
            drawMusicLabel(line, 110, y, 26, color);
        }
        else
        {
            snprintf(label, sizeof(label), "TRACK %02d", track);
            drawMusicLabel(label, 110, y, 26, color);
        }
        if (track == activeTrack)
        {
            drawMusicLabel("PLAYING", 510, y, 24, 0xFFFFA8B0);
        }
        else if (track == selectedTrack)
        {
            drawMusicLabel(snd::muted() ? "MUTED" : "STOPPED", 510, y, 24, 0xFFC0C0C0);
        }
    }

    char label[24];
    snprintf(label, sizeof(label), "TRACK %02d NOTES", selectedTrack);
    drawMusicLabel(label, 40, 334, 24, 0xFFFFE080);
    const bool showComment = msgfont::ready() && *Comment(selectedTrack);
    if (!showComment)
    {
        drawMusicLabel("NO TRACK NOTES", 40, 362, 24, 0xFFC0C0C0);
    }
    drawMusicLabel("A: PLAY   B: BACK", 40, 451, 24, 0xFFC0C0C0);
    const bool hasMore = showComment && *NextCommentPage(commentPage, true);
    if (showComment && (commentPage > 0 || hasMore))
    {
        drawMusicLabel("LEFT/RIGHT: NOTES", 400, 451, 24, 0xFFC0C0C0);
    }
}

// ================================================================ endings ====
bool Ending::Start(const char *name)
{
    Unload();
    char path[48];
    snprintf(path, sizeof(path), "nitro:/end/%s.end", name);
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return false;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    blob = malloc(size + 1);
    if (!blob || fread(blob, 1, size, f) != (size_t)size)
    {
        free(blob);
        blob = NULL;
        fclose(f);
        return false;
    }
    ((char *)blob)[size] = '\0';
    fclose(f);

    cursor = (const char *)blob;
    wait = 0;
    timer = 0;
    textColor = 0xFFFFFFFF;
    lineCount = 0;
    finished = false;
    memset(lines, 0, sizeof(lines));
    return true;
}

void Ending::Unload(void)
{
    if (blob)
    {
        free(blob);
        blob = NULL;
    }
    if (backdropTex > 0)
    {
        gfx::freeNtxRange(backdropTex, backdropCount);
        backdropTex = -1;
        backdropCount = 0;
    }
    cursor = NULL;
    finished = true;
}

void Ending::Update(void)
{
    if (!blob || finished)
    {
        return;
    }
    timer++;

    if (wait > 0)
    {
        // The player can hurry the ending along.
        if (IS_PRESSED(TH_BUTTON_SHOOT) || IS_PRESSED(TH_BUTTON_SKIP))
        {
            wait -= 4;
        }
        wait--;
        return;
    }

    const char *end = (const char *)blob + size;
    int guard = 0;
    while (cursor < end && ++guard < 64)
    {
        // Fields are NUL-terminated and lines are separated by '\n'.
        const char *tok = cursor;
        size_t len = strlen(tok);
        cursor = tok + len + 1;
        while (cursor < end && (*cursor == '\n' || *cursor == '\r'))
        {
            cursor++;
        }
        if (len == 0)
        {
            continue;
        }

        if (tok[0] == '@')
        {
            switch (tok[1])
            {
            case 'm': // music: bgm/th06_NN.mid -> the converted ADPCM track
            {
                const char *u = strrchr(tok, '_');
                if (u)
                {
                    int track = atoi(u + 1);
                    if (track > 0)
                    {
                        snd::playBgm(track, true);
                        save::unlockMusic(track);
                    }
                }
                break;
            }
            case 'b': // background image
            {
                const char *slash = strrchr(tok, '/');
                if (slash)
                {
                    char stem[32];
                    size_t n = 0;
                    for (const char *p = slash + 1; *p && *p != '.' && n < sizeof(stem) - 1; p++)
                    {
                        stem[n++] = *p;
                    }
                    stem[n] = '\0';
                    if (backdropTex > 0)
                    {
                        gfx::freeNtxRange(backdropTex, backdropCount);
                    }
                    char bp[48];
                    snprintf(bp, sizeof(bp), "nitro:/bg/%s.ntx", stem);
                    backdropTex = gfx::loadNtx(bp, &backdropCount);
                }
                break;
            }
            case 'w': // wait
                wait = atoi(tok + 2);
                return;
            case 'c': // text colour, stored as a decimal 0xRRGGBB
            {
                u32 v = (u32)strtoul(tok + 2, NULL, 10);
                textColor = 0xFF000000u | v;
                break;
            }
            case 'e': // end of script
                finished = true;
                return;
            default:
                // @s / @2 are layout hints for the original's text placement.
                break;
            }
            continue;
        }

        // A text line: scroll the box up and append.
        if (lineCount >= ENDING_MAX_LINES)
        {
            memmove(lines[0], lines[1], sizeof(lines) - sizeof(lines[0]));
            lineCount = ENDING_MAX_LINES - 1;
        }
        size_t n = len < sizeof(lines[0]) - 1 ? len : sizeof(lines[0]) - 1;
        memcpy(lines[lineCount], tok, n);
        lines[lineCount][n] = '\0';
        lineCount++;
    }

    if (cursor >= end)
    {
        finished = true;
    }
}

void Ending::Draw(void)
{
    if (backdropTex > 0)
    {
        fx xs[4] = {fx(0), fx(GAME_W), fx(0), fx(GAME_W)};
        fx ys[4] = {fx(0), fx(0), fx(GAME_H), fx(GAME_H)};
        gfx::drawSprite(backdropTex, xs, ys, fx(-4.0f), 0, 0, 256, 192, 0xFFFFFFFF, gfx::BLEND_NORMAL, false, false);
    }
    else
    {
        gfx::drawRect(fx(0), fx(0), fx(GAME_W), fx(GAME_H), fx(-4.0f), 0xFF000000, gfx::BLEND_NORMAL);
    }

    int y = 300;
    for (int i = 0; i < lineCount; i++)
    {
        msgfont::draw(lines[i], fx(48), fx(y), fx(3.0f), fx(22), textColor);
        y += 28;
    }
}

// ================================================================ replays ====
void Replay::StartRecording(void)
{
    Free();
    frames = (u16 *)malloc(REPLAY_MAX_FRAMES * sizeof(u16));
    count = 0;
    playIndex = 0;
    recording = frames != NULL;
    playing = false;
    seed = g_GameState.randomSeed;
    character = g_GameState.character;
    shotType = g_GameState.shotType;
    difficulty = (u8)g_GameState.difficulty;
    stage = (u8)g_GameState.currentStage;
}

void Replay::StopRecording(void)
{
    recording = false;
}

void Replay::Record(u16 buttons)
{
    if (!recording || !frames || count >= REPLAY_MAX_FRAMES)
    {
        return;
    }
    frames[count++] = buttons;
}

u16 Replay::Playback(void)
{
    if (!playing || !frames || playIndex >= count)
    {
        playing = false;
        return 0;
    }
    return frames[playIndex++];
}

void Replay::Free(void)
{
    if (frames)
    {
        free(frames);
        frames = NULL;
    }
    count = 0;
    playIndex = 0;
    recording = false;
    playing = false;
}

namespace
{
#pragma pack(push, 1)
struct ReplayHeader
{
    char magic[4];
    u16 seed;
    u8 character, shotType, difficulty, stage;
    u16 pad;
    u32 frames;
};
#pragma pack(pop)
} // namespace

bool Replay::Save(int slot)
{
    if (!save::available() || !frames || count <= 0)
    {
        return false;
    }
    char path[32];
    snprintf(path, sizeof(path), "/th06ds_r%d.rpy", slot);
    FILE *f = fopen(path, "wb");
    if (!f)
    {
        return false;
    }
    ReplayHeader h;
    memcpy(h.magic, "RPY1", 4);
    h.seed = seed;
    h.character = character;
    h.shotType = shotType;
    h.difficulty = difficulty;
    h.stage = stage;
    h.pad = 0;
    h.frames = (u32)count;
    fwrite(&h, 1, sizeof(h), f);
    fwrite(frames, sizeof(u16), count, f);
    fclose(f);
    return true;
}

bool Replay::Load(int slot)
{
    if (!save::available())
    {
        return false;
    }
    char path[32];
    snprintf(path, sizeof(path), "/th06ds_r%d.rpy", slot);
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        return false;
    }
    ReplayHeader h;
    if (fread(&h, 1, sizeof(h), f) != sizeof(h) || memcmp(h.magic, "RPY1", 4) != 0 || h.frames == 0 ||
        h.frames > REPLAY_MAX_FRAMES)
    {
        fclose(f);
        return false;
    }
    Free();
    frames = (u16 *)malloc(h.frames * sizeof(u16));
    if (!frames || fread(frames, sizeof(u16), h.frames, f) != h.frames)
    {
        free(frames);
        frames = NULL;
        fclose(f);
        return false;
    }
    fclose(f);
    count = (i32)h.frames;
    playIndex = 0;
    playing = true;
    recording = false;
    seed = h.seed;
    character = h.character;
    shotType = h.shotType;
    difficulty = h.difficulty;
    stage = h.stage;
    return true;
}
