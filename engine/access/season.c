/*
 * engine/access/season.c -- the season, when its sign is up and when it turns.
 *
 * The season follows the clock's month (COMM_PLAYER_SUPPORT_GetSeasonFromClock:
 * January spring, February summer, and round).  The game shows its name on a
 * sign when a save is loaded and when a new one begins (overlay 20's
 * scoreboard event); the name is a picture there, so it is taken from the
 * game's words (bank 0, lines 30 to 33).
 */
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "ui_lang.h"

#define GEV_FUNC 0x04u          /* GameEvent: the function it runs */

extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));
extern u8 GAME_DATA_GetSeason(const void *gameData) __attribute__((weak));
extern int ov020_EL_SCOREBOARD_EventMain(void *ev, int *seq, void *work) __attribute__((weak));

/* 0 to 3, or -1 before a game is loaded. */
static int season_now(void)
{
    void *gd = acc_game_data();
    const int s = gd != NULL && GAME_DATA_GetSeason != NULL ? (int)GAME_DATA_GetSeason(gd) : -1;

    return s >= 0 && s < 4 ? s : -1;
}

const char *acc_season_name(void)
{
    const int s = season_now();

    return s >= 0 ? ui_game_line(2, 0, 30u + (u32)s) : "";
}

extern void GF_STANDARD_GetCachedTime(u32 *time) __attribute__((weak));

const char *acc_clock(void)
{
    static char text[8];
    u32 t[3] = { 99, 99, 99 };          /* RTCTime: hour, minute, second */

    if (GF_STANDARD_GetCachedTime != NULL) {
        GF_STANDARD_GetCachedTime(t);
    }
    text[0] = '\0';
    if (t[0] < 24u && t[1] < 60u) {
        snprintf(text, sizeof text, "%u:%02u", (unsigned)t[0], (unsigned)t[1]);
    }
    return text;
}

struct WeatherSys;
struct FieldMap;
extern struct WeatherSys *ov021_FIELDMAP_GetWeather(struct FieldMap *fieldMap) __attribute__((weak));
extern u16 ov021_WEATHER_GetWeatherId(struct WeatherSys *sys) __attribute__((weak));

/* The weather over the walk: the game's number, 0 for none. */
static u32 weather_now(void)
{
    struct FieldMap *fm = (struct FieldMap *)ui_game_field();
    struct WeatherSys *w = fm != NULL && ov021_FIELDMAP_GetWeather != NULL ? ov021_FIELDMAP_GetWeather(fm) : NULL;

    return w != NULL && ov021_WEATHER_GetWeatherId != NULL ? ov021_WEATHER_GetWeatherId(w) : 0u;
}

const char *acc_weather_word(int id)
{
    /* the numbers of docs/test-switches.md, EIDOS_DEBUG_WEATHER */
    static const char *const name[13] = {
        "", "snow", "rain", "sandstorm", "blizzard", "heavy rain", "thunderstorm", "storm", "diamond dust", "fog", "", "",
        "sandstorm"
    };

    return id >= 0 && id < 13 && name[id][0] != '\0' ? ui_tr(name[id]) : "";
}

const char *acc_weather_name(void)
{
    return acc_weather_word((int)weather_now());
}

/* ---- the time of day ------------------------------------------------- */

/* FieldLight (ov021/field_light.c): the light's keys over a day.  Indoors and in caves they
 * are all alike, but for the third light, which only the furniture takes. */
#define FL_COUNT  0x0Cu
#define FL_KEYS   0x10u
#define FL_KEY    0x34u
#define FK_USED   0x04u             /* u8[4] */
#define FK_COLOR  0x08u             /* u16[4], 5 bits a colour */
#define FL_MOST   15u

struct FieldLight;
extern struct FieldLight *ov021_FIELDMAP_GetLight(struct FieldMap *fieldMap) __attribute__((weak));
extern u32 TIMEZONE_GetNowTimeZone(u32 season) __attribute__((weak));

/* Does the light of this place change over the day, for an eye to see? */
static int light_follows(void)
{
    struct FieldMap *fm = (struct FieldMap *)ui_game_field();
    const u8 *light = fm != NULL && ov021_FIELDMAP_GetLight != NULL ? (const u8 *)ov021_FIELDMAP_GetLight(fm) : NULL;
    const u32 n = light != NULL ? rd32(light, FL_COUNT) : 0u;
    u32 k, slot, c;

    if (n < 2u || n > FL_MOST) {
        return 0;
    }
    for (slot = 0; slot < 2u; slot++) {
        for (c = 0; c < 15u; c += 5u) {
            u32 low = 31u, high = 0;

            for (k = 0; k < n; k++) {
                const u8 *key = light + FL_KEYS + k * FL_KEY;
                const u32 v = rd8(key, FK_USED + slot) != 0u ? rd16(key, FK_COLOR + 2u * slot) >> c & 31u : 0u;

                low = v < low ? v : low;
                high = v > high ? v : high;
            }
            if (high - low >= 5u) {
                return 1;
            }
        }
    }
    return 0;
}

const char *acc_daytime(void)
{
    static const char *const word[5] = { "morning", "day", "evening", "night", "night" };
    const int s = season_now();
    const u32 t = s >= 0 && TIMEZONE_GetNowTimeZone != NULL && light_follows() ? TIMEZONE_GetNowTimeZone((u32)s) : 5u;

    return t < 5u ? ui_tr(word[t]) : "";
}

/* Told when it starts and, on the same map, when it ends. */
static void weather_tick(void)
{
    static const char *said = "", *seen = "";
    static const void *map;
    static int still;
    const char *now = acc_weather_name();
    const void *fm = ui_game_field();

    if (fm == NULL || strcmp(acc_screen_name(), "field") != 0) {
        still = 0;
        return;
    }
    still = now == seen ? still + 1 : 0;
    seen = now;
    if (still < 90 || strcmp(now, said) == 0) {
        map = still < 90 ? map : fm;
        return;
    }
    if (now[0] != '\0') {
        acc_say(ACC_QUEUE, now);
    } else if (map == fm) {
        acc_say(ACC_QUEUE, ui_tr("clear weather"));
    }
    said = now;
    map = fm;
}

void acc_season_tick(void)
{
    static int sign, said = -1;     /* the sign is up; the season said last */
    void *gs = ui_game_system();
    const void *ev = gs != NULL && GAMESYSTEM_GetEvent != NULL ? GAMESYSTEM_GetEvent(gs) : NULL;
    const int up = ev != NULL && ov020_EL_SCOREBOARD_EventMain != NULL
                   && rd32(ev, GEV_FUNC) == (u32)(uintptr_t)ov020_EL_SCOREBOARD_EventMain;
    int s;

    weather_tick();
    if (up && !sign) {
        s = season_now();
        if (s >= 0) {
            /* a sign for another season than the last one: it has just begun */
            acc_sayf(ACC_QUEUE, said >= 0 && said != s ? ui_trf("A new season: %s") : "%s", acc_season_name());
            said = s;
        }
    }
    sign = up;
}
