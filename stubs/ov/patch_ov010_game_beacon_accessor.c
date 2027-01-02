/*
 * patches: src/game/ov010/game_beacon_accessor.c GAME_BEACON_ACCESSOR_GetDetailsTrainerNo GAME_BEACON_ACCESSOR_IsActionTrainerNoInvalid
 *
 * The trainer a passer-by says to have battled: the game takes 1 to 615,
 * which are its own trainers.  Here it is as many as there are, a mod's
 * added ones too.  Else both functions are the game's.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct GameBeaconInfo GameBeaconInfo;

/* arm9/game_beacon_types.h */
#define ACTION_VALUE(i)  (*(const u16 *)((const u8 *)(i) + 0x34))
#define DETAILS_TYPE(i)  (*((const u8 *)(i) + 0x48))
#define DETAILS_VALUE(i) (*(const u16 *)((const u8 *)(i) + 0x4E))

extern u32 bw_trainer_count(void);      /* sdk/trainer_mons.c */

u16 GAME_BEACON_ACCESSOR_GetDetailsTrainerNo(const GameBeaconInfo *info)
{
    const u32 type = DETAILS_TYPE(info), no = DETAILS_VALUE(info);

    if (type < 2 || type > 4 || no == 0 || no >= bw_trainer_count())
        return 1;
    return (u16)no;
}

int GAME_BEACON_ACCESSOR_IsActionTrainerNoInvalid(GameBeaconInfo *info)
{
    return ACTION_VALUE(info) == 0 || ACTION_VALUE(info) >= bw_trainer_count();
}
