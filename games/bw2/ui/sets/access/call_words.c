/*
 * games/bw2/ui/sets/access/call_words.c -- who speaks in an Xtransceiver call
 * (apps_rare.c): the calls are another program here (ov259), with a face for
 * each of up to four people, and the one whose mouth moves is speaking.
 */
#include <stddef.h>

#include "game_mem.h"
#include "game_state.h"

#define SYS_FACES    0x14u      /* LocalTvtSystem.character (local_tvt_sys.c)  */
#define FACES_FACE   0x40u      /* LocalTvtCharaSys.chara[4] (local_tvt_chara.c) */
#define FACE_ACTIVE  0x38u      /* LocalTvtChara.active                        */

/* The LocalTvtChara, or NULL. */
const u8 *bw2_call_speaker(void)
{
    const u8 *w = (const u8 *)ui_game_app(259), *faces = w != NULL ? (const u8 *)rdp(w, SYS_FACES) : NULL;
    u32 i;

    for (i = 0; faces != NULL && i < 4u; i++) {
        const u8 *face = (const u8 *)rdp(faces, FACES_FACE + 4u * i);

        if (face != NULL && rd32(face, FACE_ACTIVE) != 0u) {
            return face;
        }
    }
    return NULL;
}
