/*
 * sdk/cries.c -- the cry a species plays.
 *
 * The game plays a cry by its index, the number of a wave archive of the
 * sound archive (arm9 pm_voice.c, PM_VOICE_LoadWave): PM_VOICE_GetCryIndex
 * gives a species its own number (Shaymin's Sky Forme 650).  A species a
 * mod adds has no wave archive at its number, so a mod names the cry in
 * eidos/tables/cries.txt:
 *
 *     <species>[.<form>] = <wave archive>
 *
 * The wave archive is a number, one of the game's cries (a species' number),
 * or a name: `<mod>:<name>` for one a mod adds to the sound archive, its
 * name in the archive for one of the game's (sdk/vfs_sdat.h, "Naming").  A
 * name that is not there leaves its line out.  A form with no line of its
 * own takes its species' line.  A later mod's line wins.  A species with no
 * line keeps the game's number, and an added one with none plays no cry (an
 * empty slot, whatever its number).
 *
 * The game reads a cry's whole file into a buffer of 0x5C30 bytes without a
 * look at its size (PM_VOICE_LoadWave), the size of its largest cry, and
 * divides by the rate and timer of its wave.  A file larger than that, or
 * without such a wave, would write past the buffer or stop the program: the
 * species plays the game's cry for it instead, or none when it has none, with
 * a line in the log.
 *
 * Starting a cry whose wave did not load stops a voice that holds no
 * channel: the game's PM_VOICE_Stop then stops channel "0", a read at
 * address 8 that does nothing on the DS and faults on the PC.  The stop
 * here leaves a channel that was never taken alone (a guarded host fix);
 * the rest is the game's own.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_numbers.h"
#include "types.h"
#include "vfs.h"
#include "vfs_sdat.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

/* ------------------------------------------------------------------ */
/* cries.txt                                                           */
/* ------------------------------------------------------------------ */

typedef struct Cry {
    u16 species, form;
    u16 wave;
} Cry;

static Cry *g_cries;
static u32 g_count, g_cap;
static int g_loaded;

/* The wave archives' names, opened for the first line that gives one. */
typedef struct Names {
    struct BwSoundNames *list;
    int opened;
} Names;

/* A line's value: a number, or a name's.  0 when no wave archive has it. */
static int wave_of(const char *value, Names *names, unsigned *wave)
{
    int id;

    if (value[strspn(value, "0123456789")] == '\0') {
        const unsigned long v = strtoul(value, NULL, 10);

        *wave = v > 0xFFFFu ? 0x10000u : (unsigned)v;
        return 1;
    }
    if (!names->opened) {
        names->opened = 1;
        names->list = bw_vfs_sound_names_open(BW_SDATM_WAVARC);
    }
    id = bw_vfs_sound_names_find(names->list, value);
    *wave = (unsigned)id;
    return id >= 0;
}

static void cry_line(const char *path, u32 line, const char *text, Names *names)
{
    unsigned species, form = 0, wave;
    int n = 0;
    u32 i;

    if ((sscanf(text, "%u.%u = %n", &species, &form, &n) != 2 || n == 0 || text[n] == '\0')
        && (form = 0, n = 0, sscanf(text, "%u = %n", &species, &n) != 1 || n == 0 || text[n] == '\0')) {
        fprintf(stderr, "eidos: %s:%u: expected `<species>[.<form>] = <wave archive>`\n", path, (unsigned)line);
        return;
    }
    if (!wave_of(text + n, names, &wave)) {
        fprintf(stderr, "eidos: %s:%u: %s: there is no wave archive of this name, the line is left out\n", path,
                (unsigned)line, text + n);
        return;
    }
    if (species == 0 || species > 0xFFFFu || form > 0xFFFFu || wave > 0xFFFFu) {
        fprintf(stderr, "eidos: %s:%u: a number past 65535\n", path, (unsigned)line);
        return;
    }
    for (i = 0; i < g_count; i++) {
        if (g_cries[i].species == species && g_cries[i].form == form) {
            g_cries[i].wave = (u16)wave;    /* (a later mod's line wins) */
            return;
        }
    }
    if (g_count == g_cap) {
        u32 cap = g_cap != 0 ? g_cap * 2u : 32u;
        Cry *grown = (Cry *)realloc(g_cries, cap * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        g_cries = grown;
        g_cap = cap;
    }
    g_cries[g_count].species = (u16)species;
    g_cries[g_count].form = (u16)form;
    g_cries[g_count].wave = (u16)wave;
    g_count++;
}

static void load(void)
{
    Names names = { NULL, 0 };
    u32 m;

    g_loaded = 1;
    g_count = 0;
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[256];
        FILE *f;
        u32 n = 0;

        if (root == NULL || strlen(root) + 32 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "cries.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            char *s = line, *e, *h;

            n++;
            if ((h = strchr(s, '#')) != NULL) {
                *h = '\0';
            }
            while (*s == ' ' || *s == '\t') {
                s++;
            }
            e = s + strlen(s);
            while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) {
                *--e = '\0';
            }
            if (*s != '\0') {
                cry_line(path, n, s, &names);
            }
        }
        fclose(f);
    }
    bw_vfs_sound_names_close(names.list);
}

/* ------------------------------------------------------------------ */
/* A cry the game can hold                                             */
/* ------------------------------------------------------------------ */

struct NNSSndArcWaveArcInfo;

extern struct NNSSndArcWaveArcInfo *NNS_SndArcGetWaveArcInfo(int entryNo) GAME_FN;
extern u32 NNS_SndArcGetFileSize(u32 fileId) GAME_FN;
extern int NNS_SndArcReadFile(u32 fileId, void *dst, int length, u32 offset) GAME_FN;

#define SWAR_HEAD   0x40u       /* a wave archive's head, up to wave 0's offset */
#define WAVE_HEAD   12u

static u8 g_told[0x10000 / 8];  /* the wave archives the log has named */

/* Whether the wave archive can be played as a cry; one that is not there
 * is the game's own case (no cry). */
static int cry_plays(u32 wave)
{
    const u32 *info;
    u32 fid, size, head[SWAR_HEAD / 4];     /* [2] the file size, [14] the count, [15] wave 0 */
    u16 rate[2];
    const char *why = NULL;

    if (NNS_SndArcGetWaveArcInfo == NULL || (info = (const u32 *)(const void *)NNS_SndArcGetWaveArcInfo((int)wave)) == NULL) {
        return 1;
    }
    fid = *info & 0xFFFFFFu;            /* (the record: a 24-bit file id, 8 flags) */
    size = NNS_SndArcGetFileSize(fid);
    if (size > BW_SDATM_CRY_BYTES) {
        why = "it is too large";
    } else if (size < SWAR_HEAD || NNS_SndArcReadFile(fid, head, sizeof head, 0) != (int)sizeof head
               || head[2] > size || head[14] == 0 || head[15] > head[2] || head[2] - head[15] < WAVE_HEAD
               || NNS_SndArcReadFile(fid, rate, sizeof rate, head[15] + 2) != (int)sizeof rate
               || rate[0] == 0 || rate[1] == 0) {
        why = "it holds no whole wave with a rate";
    }
    if (why == NULL) {
        return 1;
    }
    if ((g_told[(wave & 0xFFFFu) / 8] & 1u << wave % 8) == 0) {
        g_told[(wave & 0xFFFFu) / 8] |= (u8)(1u << wave % 8);
        fprintf(stderr, "eidos: wave archive %u, %u bytes, cannot be a cry: %s (the game holds one wave, %u bytes at most); "
                        "it is not played\n", (unsigned)wave, (unsigned)size, why, (unsigned)BW_SDATM_CRY_BYTES);
    }
    return 0;
}

/* The mod list changed (sdk/bw_limits.c): read again when next asked. */
void bw_cries_forget(void)
{
    g_loaded = 0;
    memset(g_told, 0, sizeof g_told);
}

static int lookup(u32 species, u32 form, u32 *wave)
{
    u32 i;

    for (i = 0; i < g_count; i++) {
        if (g_cries[i].species == species && g_cries[i].form == form) {
            *wave = g_cries[i].wave;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The game's two functions                                            */
/* ------------------------------------------------------------------ */

#ifdef GAME_CRY_FORMS
extern void *GAME_CRY_FORMS;        /* { species, form, wave archive }, u16 each */
#endif

/* The cry of a species without a line. */
static u32 game_cry(u32 species, u32 form)
{
    /* the game's: the species' own number, and a form's (Shaymin's Sky
     * Forme 650, in Black and White the only one) */
#ifdef GAME_CRY_FORMS
    const u16 *row = (const u16 *)GAME_CRY_FORMS;
    u32 i;

    for (i = 0; i < GAME_CRY_FORM_ROWS; i++, row += 3) {
        if (row[0] == species && row[1] == form) {
            return row[2];
        }
    }
#else
    if (species == 492 && form == 1) {
        return 650;
    }
#endif
#ifdef GAME_FIRST_ACTOR
    if (species >= GAME_FIRST_ACTOR && species <= GAME_CRY_ACTOR_LAST) {
        return species;
    }
#endif
    /* an added species with no line plays no cry: wave archive 651 (691 in
     * Black 2 and White 2), past the game's cries.  The archive's slots from
     * there to 999 hold nothing, and the merge appends a mod's wave archives
     * past the game's (sdk/vfs_sdat.h), so it stays empty; the species' own
     * number would reach the game's music and sound effect waves (1000 on)
     * and mods' waves. */
    return species > GAME_SPECIES_LAST ? GAME_CRY_EMPTY : species;
}

void PM_VOICE_GetCryIndex(u32 species, u32 form, u32 *cryIndex)
{
    if (!g_loaded) {
        load();
    }
    if ((lookup(species, form, cryIndex) || (form != 0 && lookup(species, 0, cryIndex))) && cry_plays(*cryIndex)) {
        return;
    }
    *cryIndex = game_cry(species, form);
    if (!cry_plays(*cryIndex)) {
        *cryIndex = GAME_CRY_EMPTY;
    }
}

struct PmVoice;
struct NNSSndWaveOutHandle;

extern void NNS_SndWaveOutStop(struct NNSSndWaveOutHandle *handle) GAME_FN;
extern void NNS_SndWaveOutWaitIdle(struct NNSSndWaveOutHandle *handle) GAME_FN;
extern void NNSi_SndWaveOutUnlockChannel(u32 *channelNoPtr) GAME_FN;
extern void PM_VOICE_ResetParams(struct PmVoice *voice) GAME_FN;

/* struct PmVoice (arm9 pm_voice.c): active 0x00, channelA 0x14, channelB
 * 0x18, dual 0x2C.  The DS offsets: the voice is ARM9 data, laid out by the
 * game on every build. */
#define V_ACTIVE(v)   (*(u32 *)((char *)(v) + 0x00))
#define V_CHANNEL(v, k) (*(void **)((char *)(v) + 0x14 + 4 * (k)))
#define V_DUAL(v)     (*(u32 *)((char *)(v) + 0x2C))

void PM_VOICE_Stop(struct PmVoice *voice)
{
    if (V_CHANNEL(voice, 0) != NULL) {          /* (a voice that took no channel: nothing to stop) */
        NNS_SndWaveOutStop((struct NNSSndWaveOutHandle *)V_CHANNEL(voice, 0));
        NNS_SndWaveOutWaitIdle((struct NNSSndWaveOutHandle *)V_CHANNEL(voice, 0));
        NNSi_SndWaveOutUnlockChannel((u32 *)V_CHANNEL(voice, 0));
    }
    if (V_DUAL(voice) == 1 && V_CHANNEL(voice, 1) != NULL) {
        NNS_SndWaveOutStop((struct NNSSndWaveOutHandle *)V_CHANNEL(voice, 1));
        NNS_SndWaveOutWaitIdle((struct NNSSndWaveOutHandle *)V_CHANNEL(voice, 1));
        NNSi_SndWaveOutUnlockChannel((u32 *)V_CHANNEL(voice, 1));
    }
    V_ACTIVE(voice) = 0;
    PM_VOICE_ResetParams(voice);
}

/*
 * arm9/pm_voice.c: reads the volume of a cry from archive 194 (BW1) or 0xBF
 * (BW2).  The game clamps any species past GAME_CRY_ACTOR_LAST to 1
 * (Bulbasaur).  For an added species, ask PM_VOICE_GetCryIndex first: if it
 * plays one of the game's cries, use that cry's own volume; for a custom mod
 * wave archive (or none), use full volume (0x7F) instead of Bulbasaur's.
 */
#ifdef EIDOS_BW2
#define CRY_VOLUME_ARC 0xBFu
#else
#define CRY_VOLUME_ARC 194u
#endif
#ifndef GAME_CRY_ACTOR_LAST
#define GAME_CRY_ACTOR_LAST GAME_SPECIES_LAST
#endif
extern void ARC_TOOL_ReadMember(void *dst, u32 arcId, u32 memberId) GAME_FN;
extern int PERAPVOICE_IsRecorded(const void *voice) GAME_FN;
extern const void *PERAPVOICE_GetSamples(const void *voice) GAME_FN;
extern void PERAPVOICE_Unpack(s8 *dst, const s8 *src) GAME_FN;
extern u32 GFL_USE_GetRandom(u32 range) GAME_FN;

u32 PM_VOICE_PrepareCry(u32 species, u32 form, void **recordedVoice, u8 **data,
                        u32 *dataSize, u32 *sampleRate, u32 *frequency, s8 *volume)
{
    u16 record[2];
    u32 cry = species;

    if (species < 1u) {
        cry = 1u;
    } else if (species > GAME_CRY_ACTOR_LAST) {
        PM_VOICE_GetCryIndex(species, form, &cry);
        if (cry < 1u || cry > GAME_CRY_ACTOR_LAST) {
            *volume = 0x7F;
            return 0;
        }
    }
    ARC_TOOL_ReadMember(record, CRY_VOLUME_ARC, cry);
    *volume = (s8)record[1];
    if (recordedVoice == NULL) {
        return 0;
    }
    if (species == 441u && form == 0u && PERAPVOICE_IsRecorded(recordedVoice[0]) == 1) {
        PERAPVOICE_Unpack((s8 *)data[0], (const s8 *)PERAPVOICE_GetSamples(recordedVoice[0]));
        *dataSize = 0x1FF4u;
        *sampleRate = 0x1FF4u;
        *volume = 0x78;
        *frequency = GFL_USE_GetRandom(0x2000u) + 0x8000u;
        return 1;
    }
    return 0;
}
