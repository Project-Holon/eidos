/*
 * patches: src/game/ov093/btl_server_cmd.c BTL_SERVER_CMD_ReadNext
 *
 * eidos's own server command for the battle gimmicks (docs/battle-gimmicks.md,
 * sdk/battle_gimmick.h BW_GIMMICK_CMD): id 0x60, past the game's last id
 * (0x5F, the filler).  The game's layout table gBtlServerCmdLayouts has a byte
 * for each of its own ids only, so the reader gives this id its layout here:
 * 0x54, a byte, a byte and two halfwords (the sub-op, the Pokemon, two
 * values), the packing the game's own commands of that shape use.  The
 * server writes it with BTL_SERVER_CMD_WriteCommand and the same layout
 * (stubs/ov/patch_ov093_btl_server_flow_gimmick.c), and the client runs it
 * (stubs/ov/patch_ov093_btl_client_gimmick.c).  Every other id reads as the
 * game's.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

/* btl_server_cmd_types.h */
typedef struct {
    u32 writePos;
    u32 readPos;
    u8 data[3000];
} BtlServerCmdQueue;

#define BTL_SERVER_CMD_ID_NONE   0x5E
#define BTL_SERVER_CMD_ID_FILLER 0x5F
#define GIMMICK_CMD              0x60   /* sdk/battle_gimmick.h BW_GIMMICK_CMD */
#define GIMMICK_CMD_LAYOUT       0x54   /* BW_GIMMICK_CMD_LAYOUT */

extern const u8 gBtlServerCmdLayouts[];
extern u8 BTL_SERVER_CMD_ReadU8(BtlServerCmdQueue *queue);
extern u32 BTL_SERVER_CMD_ReadU16(BtlServerCmdQueue *queue);
extern void BTL_SERVER_CMD_ReadFixedArgs(BtlServerCmdQueue *queue, int layout, s32 *args);
extern void BTL_SERVER_CMD_ReadVariableArgs(BtlServerCmdQueue *queue, u8 id, s32 *args);

/*
 * Reads the next command into args, skipping filler records; returns its id,
 * or BTL_SERVER_CMD_ID_NONE when the read cursor reaches the write cursor.
 */
int BTL_SERVER_CMD_ReadNext(BtlServerCmdQueue *queue, s32 *args)
{
    int id;
    u8 layout;

    id = (int)BTL_SERVER_CMD_ReadU16(queue);
    while (id == BTL_SERVER_CMD_ID_FILLER) {
        u8 skip = BTL_SERVER_CMD_ReadU8(queue);

        queue->readPos += skip;
        if (queue->readPos >= queue->writePos) {
            return BTL_SERVER_CMD_ID_NONE;
        }
        id = (int)BTL_SERVER_CMD_ReadU16(queue);
    }
    layout = id == GIMMICK_CMD ? GIMMICK_CMD_LAYOUT : gBtlServerCmdLayouts[id];
    if (layout != 0 && layout != 0x10) {
        BTL_SERVER_CMD_ReadFixedArgs(queue, layout, args);
    } else {
        BTL_SERVER_CMD_ReadVariableArgs(queue, (u8)id, args);
    }
    return id;
}
