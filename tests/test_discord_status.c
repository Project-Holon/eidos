/*
 * tests/test_discord_status.c -- the words and the timing of the player's
 * status in Discord (sdk/discord_status.c).
 */

#include <string.h>

#include "discord_status.h"
#include "port_test.h"

static BwDiscordStatus status(const char *doing)
{
    BwDiscordStatus s;

    memset(&s, 0, sizeof s);
    s.game = 'B';
    strcpy(s.doing, doing);
    return s;
}

static const char *clean(const char *text)
{
    static char line[BW_DISCORD_LINE_MAX];

    strcpy(line, text);
    bw_discord_line_clean(line);
    return line;
}

static void words(void)
{
    char line[16] = "", json[512], small[40];
    BwDiscordStatus s = status("Route 4");

    bw_discord_line_add(line, sizeof line, "Route 4");
    bw_discord_line_add(line, sizeof line, "");
    bw_discord_line_add(line, sizeof line, "much too long");
    bw_discord_line_add(line, sizeof line, "8 up");
    BW_CHECK_EQ("the parts of a line", strcmp(line, "Route 4, 8 up"), 0);

    BW_CHECK_EQ("blanks and breaks", strcmp(clean(" a\n  b "), "a b"), 0);
    BW_CHECK_EQ("PK MN", strcmp(clean("\xE2\x92\x86\xE2\x92\x87 Ranger"), "PKMN Ranger"), 0);
    BW_CHECK_EQ("a private character", strcmp(clean("a\xEE\x80\x80" "b"), "ab"), 0);
    BW_CHECK_EQ("a letter cut in two", strcmp(clean("Pok\xC3"), "Pok"), 0);

    strcpy(s.more, "say \"hi\" \\");
    BW_CHECK_EQ("fits", bw_discord_status_json(&s, 1700000000, json, sizeof json) == strlen(json), 1);
    BW_CHECK_EQ("quotes", strstr(json, "\"state\":\"say \\\"hi\\\" \\\\\"") != NULL, 1);
    BW_CHECK_EQ("the start", strstr(json, "\"start\":1700000000}") != NULL, 1);
    BW_CHECK_EQ("no player yet", strstr(json, "small_image") == NULL, 1);
    strcpy(s.more, "x");
    (void)bw_discord_status_json(&s, 0, json, sizeof json);
    BW_CHECK_EQ("one character is no line", strstr(json, "state") == NULL, 1);
    BW_CHECK_EQ("does not fit", bw_discord_status_json(&s, 0, small, sizeof small), 0);
}

static void timing(void)
{
    BwDiscordHold h;
    const BwDiscordStatus a = status("Route 4"), b = status("Castelia City"), u = status("Exploring Unova");

    memset(&h, 0, sizeof h);
    BW_CHECK_EQ("nothing said yet", bw_discord_hold(&h, NULL, &u, 1000), 0);
    BW_CHECK_EQ("the first shows at once", bw_discord_hold(&h, &a, &u, 1250), 1);
    BW_CHECK_EQ("the same", bw_discord_hold(&h, &a, &u, 1500), 0);
    BW_CHECK_EQ("a new one waits", bw_discord_hold(&h, &b, &u, 2000), 0);
    BW_CHECK_EQ("... and is gone again", bw_discord_hold(&h, &a, &u, 3000), 0);
    BW_CHECK_EQ("it waits anew", bw_discord_hold(&h, &b, &u, 3600), 0);
    BW_CHECK_EQ("still", bw_discord_hold(&h, &b, &u, 5000), 0);
    BW_CHECK_EQ("then shows", bw_discord_hold(&h, &b, &u, 5100), 1);
    BW_CHECK_EQ("loading keeps it", bw_discord_hold(&h, NULL, &u, 15000), 0);
    BW_CHECK_EQ("too long: unknown", bw_discord_hold(&h, NULL, &u, 15200), 0);
    BW_CHECK_EQ("... shows after its wait", bw_discord_hold(&h, NULL, &u, 16700), 1);
    BW_CHECK_EQ("... with its words", strcmp(h.shown.doing, "Exploring Unova"), 0);
}

int main(void)
{
    words();
    timing();
    BW_REPORT("test_discord_status");
}
