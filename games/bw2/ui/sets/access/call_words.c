/*
 * games/bw2/ui/sets/access/call_words.c -- who speaks in an Xtransceiver call
 * (apps_rare.c): the calls are another program here (ov259), with a face for
 * each of up to four people.  A mark beside a name says who is speaking
 * (LOCAL_TVT_CHARA_SYS_ShowCursor), and it stands there before the words do.
 */
#include <stddef.h>

#include "game_mem.h"
#include "game_state.h"

#define SYS_FACES    0x14u      /* LocalTvtSystem.character (local_tvt_sys.c)    */
#define FACES_FACE   0x40u      /* LocalTvtCharaSys.chara[4] (local_tvt_chara.c) */
#define FACES_MARK   0x6Cu      /* LocalTvtCharaSys.cursor: ClactActor*          */
#define FACE_WIDTH   0x07u      /* LocalTvtChara.labelWidth: u8, the name's dots */

struct ClactVec2 { s16 x, y; };
extern u32  CLACT_GetActorDrawEnable(void *actor);
extern void CLACT_GetActorSurfacePos(void *actor, struct ClactVec2 *out, u16 space);

/* The LocalTvtChara, or NULL. */
const u8 *bw2_call_speaker(void)
{
    static const struct { u8 x, y; } name[4] = { { 0, 0 }, { 16, 0 }, { 0, 12 }, { 16, 12 } };           /* sLocalTvtNamePositions */
    const u8 *w = (const u8 *)ui_game_app(259), *faces = w != NULL ? (const u8 *)rdp(w, SYS_FACES) : NULL;
    void *mark = faces != NULL ? (void *)rdp(faces, FACES_MARK) : NULL;
    struct ClactVec2 at;
    u32 i;

    if (mark == NULL || CLACT_GetActorDrawEnable(mark) == 0u) {
        return NULL;
    }
    CLACT_GetActorSurfacePos(mark, &at, 0);
    for (i = 0; i < 4u; i++) {
        const u8 *face = (const u8 *)rdp(faces, FACES_FACE + 4u * i);

        if (face != NULL && at.x == name[i].x * 8 + 80 + (s32)face[FACE_WIDTH] / 2 && at.y == name[i].y * 8 + 16) {
            return face;
        }
    }
    return NULL;
}
