/*
 * sdk/game_addr.h -- the fixed DS addresses the engine reads, by name.
 *
 * The game's tables and programs stand at fixed places of its memory, in the
 * ARM9 program or in an overlay (several overlays can load at one place, so
 * an address is only good while its own overlay is in).  engine/ names each
 * one it reads here and nowhere else.  The comment beside a define starts
 * with the name and the overlay aletheia gives the address, and the test
 * check_game_addr (tools/check_game_addr.py) compares the two.
 *
 * They are English Black's.  For another cartridge the readers go through
 * the language map (sdk/langmap.h).
 */

#ifndef EIDOS_SDK_GAME_ADDR_H
#define EIDOS_SDK_GAME_ADDR_H

/* ARM9 program */
#define GA_TIME_ZONE_LIGHT         0x0209DF10u   /* _TimeZoneLightTable arm9: the light of each time of day */
#define GA_PROC_MAIN               0x0209DF9Cu   /* d_0209DF9C arm9: the ProcData of the game itself, after the title */
#define GA_ZONE_SPECIAL_KIND       0x0209E026u   /* _ZoneSpecialKindTable arm9 */
#define GA_WEATHER_LIGHT_MEMBER    0x0209E054u   /* sub_0209E054_Map arm9: the light member of each weather (ZONEDATA_GetLightTableMember) */
#define GA_ICON_PALETTE            0x0209E474u   /* _IconPaletteTable arm9: the palette of each Pokemon icon */
#define GA_BALL_ITEM               0x0209E904u   /* sItemBallIdTable arm9: 25 pairs */
#define GA_ITEM_GFX_MEMBER         0x0209EB6Cu   /* item_gfx_member arm9: the icon and palette member of each item */
#define GA_SIN_COS                 0x020A1B38u   /* FX_SinCosTable_ arm9: 4096 pairs (sin, cos) */
#define GA_ATAN                    0x020A5B38u   /* FX_AtanIdxTable_ arm9: 129 entries */

/* Overlay 10: the field scripts */
#define GA_OV010_FLY_WARPS         0x02170FECu   /* d_02170FEC ov010: 17 entries of 0x14 bytes: u16 flag, u16 bits (bit 0: a fly destination) */
#define GA_OV010_PROC_CARD         0x02172614u   /* g_02172614 ov010: the ProcData of the Trainer Card (overlay 111) */

/* Overlay 21: the field */
#define GA_OV021_BASE              0x02187F00u   /* load ov021: the place the overlay loads at */
#define GA_OV021_WEATHER_SHEETS    0x021D8850u   /* gWeatherBillboardDescs ov021: { u16 width, u16 height, u32 distance, u8 id } x 2 */
#define GA_OV021_WEATHER_KINDS     0x021D8868u   /* gWeatherTable ov021: { kind def, overlay id } a weather id */
#define GA_OV021_TILE_NORMALS      0x021DB9A0u   /* gTileNormalTable ov021: s16 triples */
#define GA_OV021_TILE_DISTS        0x021DC158u   /* gTilePlaneDistTable ov021: fx32 */

/* Overlays 24 to 28: the weathers, which load at one place */
#define GA_WEATHER_BASE            0x021EE740u   /* load ov028: the place the overlay loads at */
#define GA_OV025_BLIZZARD_STEP_Y   0x021EF75Cu   /* gBlizzardFogScrollStepY ov025: the Y steps, then at + 9 the X steps */
#define GA_OV025_BLIZZARD_WIND_X   0x021EF770u   /* gBlizzardWindSpeedX ov025 */
#define GA_OV025_BLIZZARD_WIND_Y   0x021EF780u   /* gBlizzardWindSpeedY ov025 */
#define GA_OV025_SNOW_WOBBLE       0x021EF790u   /* gSnowWobbleOffsetX ov025 */
#define GA_OV026_THUNDER_SPEED     0x021EFD08u   /* gWeatherThunderstormSpeedScale ov026 */
#define GA_OV026_STORM_LAYER       0x021EFD3Cu   /* gWeatherStormGustLayerScale ov026 */
#define GA_OV026_STORM_WIND        0x021EFD74u   /* gWeatherStormGustWindX ov026 */
#define GA_OV027_SAND_GUST_X       0x021EEB48u   /* gSandstormGustSpeedX ov027 */
#define GA_OV027_SAND_GUST_Y       0x021EEB68u   /* gSandstormGustSpeedY ov027 */
#define GA_OV028_FOG_SLOPE         0x021EEA80u   /* gFogSlopeByCameraState ov028 */
#define GA_OV028_FOG_OFFSET        0x021EEAA4u   /* gFogOffsetByCameraState ov028 */

/* Overlay 43: the Driftveil Gym */
#define GA_OV043_BASE              0x021F36C0u   /* load ov043: the place the overlay loads at */
#define GA_OV043_LIFT_ANIME0       0x021F4308u   /* g_021F4308 ov043: the animation members of the lift's first model */
#define GA_OV043_LIFT_ANIME1       0x021F4310u   /* g_021F4310 ov043: ... and of its second */
#define GA_OV043_LIFT_FLIP         0x021F4328u   /* sLiftElevatorLiftAnimeFlip ov043: an int a lift */
#define GA_OV043_LIFT_ZONES        0x021F4480u   /* sLiftElevatorLiftZones ov043: 6 of 6 ints */
#define GA_OV043_FIXED_AREAS       0x021F4510u   /* sLiftElevatorFixedHeightAreas ov043: 8 of 5 ints */

/* The title (overlay 88) and the programs the game opens */
#define GA_OV088_PROC_TITLE        0x021BD574u   /* d_021BD574 ov088: ProcData: the title screen */
#define GA_OV088_PROC_MENU         0x021BD66Cu   /* d_021BD66C ov088: ProcData: the title menu */
#define GA_OV088_PROC_INTRO        0x021BD818u   /* d_021BD818 ov088: ProcData: the professor's questions */
#define GA_OV088_PROC_LOGO         0x021BD8E8u   /* d_021BD8E8 ov088: ProcData: the company logos */
#define GA_OV070_PROC_BAG          0x021BB96Cu   /* gItemMenuProcData ov070 */
#define GA_OV091_STAT_IDS          0x021BECE4u   /* gPlistStatParamIds ov091: the six stats of the level-up window */
#define GA_OV110_PROC_PMS          0x021C39B8u   /* gPmsSelectProcData ov110 */
#define GA_OV136_PROC_MAILBOX      0x021C78A4u   /* gMbSeqProcData ov136 */
#define GA_OV119_PROC_TRADE        0x021E7608u   /* gPokemonTradeProcData ov119 */
#define GA_OV131_PROC_SUMMARY      0x021DC800u   /* gPokeStatusProcData ov131 */
#define GA_OV131_RIBBONS           0x021DC2F8u   /* P_STA_RIBBON_InfoTable ov131 */
#define GA_OV170_UPDATE_SLOTS      0x021DD530u   /* BOX2_MAIN_UpdateBoxSlots ov170: a function */
#define GA_OV170_STATE_USE_ITEM    0x021E9010u   /* BOX2_SEQ_StateUseItem ov170: a function */
#define GA_OV093_BG_MESSAGE        0x021F3930u   /* gBtlvScuBgTemplateMsg ov093: the battle's background layers */
#define GA_OV093_BG_NAME           0x021F3950u   /* gBtlvScuBgTemplateName ov093 */
#define GA_OV093_BG_BACK           0x021F3970u   /* gBtlvScuBgTemplateBack ov093 */
#define GA_OV194_PROC_NAME         0x021F5580u   /* gNameInProcData ov194 */
#define GA_OV219_PROC_GEONET       0x02185F0Cu   /* d_02185F0C ov219: ProcData: the Geonet globe */
#define GA_OV221_PROC_AWARD        0x021BA1A4u   /* gChihouZukanAwardProcData ov221 */
#define GA_OV222_PROC_AWARD        0x021BA250u   /* gZenkokuZukanAwardProcData ov222 */
#define GA_OV223_PROC_STARTER      0x021BC8C4u   /* gPselProcData ov223 */
#define GA_OV224_PROC_SUBWAY_MAP   0x021B9BF8u   /* gSubwayMapProcData ov224 */
#define GA_OV225_PROC_MANUAL       0x021BBDE4u   /* d_021BBDE4 ov225: ProcData: the game manual */

/* Overlay 93: the battle */
#define GA_OV093_MSG_STATE         0x021F6398u   /* gBtlMsgState ov093: the battle's message builder */

/* Overlay 94: the battle's picture */
#define GA_OV094_BASE              0x021F6560u   /* load ov094: the place the overlay loads at */
#define GA_OV094_SLOT_SINGLE       0x0220A050u   /* gBtlvMcssSlotPosSingle ov094: VecFx32 a place */
#define GA_OV094_SLOT_DOUBLE       0x0220A080u   /* gBtlvMcssSlotPosDouble ov094 */
#define GA_OV094_SLOT_TRAINER      0x0220A110u   /* gBtlvMcssSlotPosTrainer ov094 */
#define GA_OV094_SLOT_TRIPLE       0x0220A158u   /* gBtlvMcssSlotPosTriple ov094 */
#define GA_OV094_SLOT_ROTATION     0x0220A1A0u   /* gBtlvMcssSlotPosRotation ov094 */
#define GA_OV094_INTRO_PICK_B      0x0220AC78u   /* gBtlvIntroPickTableB ov094 */
#define GA_OV094_CAM_CLOSE         0x0220ACA0u   /* d_0220ACA0 ov094: six VecFx32 (btlv_effvm.c, as all below) */
#define GA_OV094_CAM_EYE           0x0220ACE8u   /* d_0220ACE8 ov094 */
#define GA_OV094_CAM_TARGET        0x0220AD00u   /* d_0220AD00 ov094 */
#define GA_OV094_CAM_EYE_MULTI     0x0220ADD8u   /* d_0220ADD8 ov094 */
#define GA_OV094_CAM_TARGET_MULTI  0x0220AE20u   /* d_0220AE20 ov094 */
#define GA_OV094_EFF               0x0220AF20u   /* gBtlvEff ov094: a pointer: the battle picture's record */

#endif /* EIDOS_SDK_GAME_ADDR_H */
