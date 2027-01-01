/*
 * Listening categories for the PC mixer. The game assigns a sequence ID to
 * an allocated SDK player. Match that ID to the active SDAT's own symbols,
 * then carry the category to each note through the ARM7 sequencer.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arm7/snd_hw.h"
#include "arm7/snd_seq.h"
#include "audio.h"
#include "dsmem.h"
#include "port.h"

static u8 *g_categories;
static u32 g_category_count;
static int g_archive_read;

static int move_number(const char *name)
{
    return name[0] >= '0' && name[0] <= '9'
        && name[1] >= '0' && name[1] <= '9'
        && name[2] >= '0' && name[2] <= '9' && name[3] == '_';
}

static int sound_category(const char *name)
{
    if (name == NULL)
        return BW_SOUND_OTHER;
    if (strncmp(name, "SEQ_BGM_", 8) == 0 || strncmp(name, "SEQ_ME_", 7) == 0)
        return BW_SOUND_MUSIC;
    if ((strncmp(name, "SEQ_SE_W", 8) == 0 && move_number(name + 8))
        || (strncmp(name, "SEQ_SE_SW_W", 11) == 0 && move_number(name + 11))
        || strncmp(name, "SEQ_SE_KOUKA_", 13) == 0)
        return BW_SOUND_MOVE;
    if (strncmp(name, "SEQ_SE_SELECT", 13) == 0 || strncmp(name, "SEQ_SE_DECIDE", 13) == 0
        || strncmp(name, "SEQ_SE_CANCEL", 13) == 0 || strncmp(name, "SEQ_SE_SYS_", 11) == 0
        || strncmp(name, "SEQ_SE_ERROR", 12) == 0)
        return BW_SOUND_MENU;
    return BW_SOUND_OTHER;
}

static void read_archive_categories(void)
{
    const char *file = bw_data_exists("swan_sound_data.sdat") ? "swan_sound_data.sdat" : "wb_sound_data.sdat";
    char path[1024];
    BwSdat archive;
    u32 i, count;

    g_archive_read = 1;
    if (!bw_data_exists(file) || bw_data_path(path, sizeof path, file) != 0 || bw_sdat_load(&archive, path) != 0)
        return;
    count = bw_sdat_count(&archive, BW_SDAT_SEQ);
    g_categories = (u8 *)calloc(count, sizeof *g_categories);
    if (g_categories != NULL) {
        g_category_count = count;
        for (i = 0; i < count; i++)
            g_categories[i] = (u8)sound_category(bw_sdat_name(&archive, BW_SDAT_SEQ, i));
    }
    bw_sdat_close(&archive);
}

/* SndHandle.player is the first member; SndSeqPlayer.playerNo is at 0x3c
 * in the two game SDK layouts. This is the physical ARM7 player number,
 * distinct from the logical player's sound priority group. */
static void set_player_category(const void *handle, u32 seq, int category)
{
    const u8 *player = NULL;
    const char *trace = getenv("EIDOS_SOUND_MIX_TRACE");

    if (handle != NULL)
        memcpy(&player, handle, sizeof player);
    if (player == NULL || !bw_ds_game_ptr(player))
        return;
    bw_sndseq_set_output_category(player[0x3c], category);
    if (trace != NULL && *trace == '1')
        fprintf(stderr, "sound category: player %u, sequence %u, category %d\n",
                (unsigned)player[0x3c], (unsigned)seq, category);
}

extern void __real_NNSi_SndHandleSetSeqNo(void *handle, u32 seq);
extern void __real_NNSi_SndHandleSetSeqArc(void *handle, u32 arc, u32 index);

void __wrap_NNSi_SndHandleSetSeqNo(void *handle, u32 seq)
{
    __real_NNSi_SndHandleSetSeqNo(handle, seq);
    if (!g_archive_read)
        read_archive_categories();
    set_player_category(handle, seq, seq < g_category_count ? g_categories[seq] : BW_SOUND_OTHER);
}

void __wrap_NNSi_SndHandleSetSeqArc(void *handle, u32 arc, u32 index)
{
    __real_NNSi_SndHandleSetSeqArc(handle, arc, index);
    set_player_category(handle, arc, BW_SOUND_OTHER);
}
