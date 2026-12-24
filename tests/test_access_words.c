/*
 * tests/test_access_words.c -- the text side of the speech (engine/access/):
 * lines built from pieces, the game's texts cleaned and cut into pages, and
 * the names of people and things.  No game data: the archives and the text
 * printer here are the test's own.
 */
#include <string.h>

#include "access.h"
#include "game_text.h"
#include "input.h"
#include "port.h"
#include "port_test.h"
#include "ui_lang.h"
#include "world_map.h"

void acc_message_frame(void);

#define CHECK_TEXT(label, got, want)                                       \
    do {                                                                   \
        const char *g_ = (got), *w_ = (want);                              \
        bw_checks++;                                                       \
        if (strcmp(g_, w_) != 0) {                                         \
            bw_failures++;                                                 \
            printf("  FAIL %-40s got \"%s\", want \"%s\"\n", (label), g_, w_); \
        }                                                                  \
    } while (0)

/* ---- what the files under test call --------------------------------- */

static char g_said[2048];       /* "[now] ..." and "[queue] ..." since the last look */
static int g_on = 1, g_battle;
static u32 g_frame = 1;

int acc_on(void) { return g_on; }
int acc_battle_on(void) { return g_battle; }

void acc_say(unsigned how, const char *utf8)
{
    const size_t n = strlen(g_said);

    snprintf(g_said + n, sizeof g_said - n, "%s%s %s", n > 0 ? " | " : "", how == ACC_NOW ? "[now]" : "[queue]", utf8);
}

static const char *said(void)
{
    static char out[sizeof g_said];

    strcpy(out, g_said);
    g_said[0] = '\0';
    return out;
}

int acc_on_pad(void) { return 0; }
const char *ui_tr(const char *en) { return en; }
const char *ui_trf(const char *fmt) { return fmt; }
u32 bw_input_frame_number(void) { return g_frame; }

/* Characters up to 0x7F; a tag (0xF000, its code, a count, its numbers)
 * says nothing; 0xFFFE a line break. */
int ui_utf8(const u16 *u, int n, char *out, int cap, unsigned flags)
{
    int i, at = 0;

    (void)flags;
    for (i = 0; i < n && u[i] != 0xFFFFu && at + 1 < cap; i++) {
        if (u[i] == 0xF000u) {
            i += 2 + (int)u[i + 2];
        } else {
            out[at++] = u[i] == 0xFFFEu ? '\n' : (char)u[i];
        }
    }
    out[at] = '\0';
    return at;
}

const char *ui_game_line(int arc, int member, u32 index)
{
    static char s[64];

    if (arc == 2 && member == 191 && index == 7u) {
        return "\xE2\x92\x86\xE2\x92\x87 Ranger";
    }
    if (arc == 2 && member == 70) {
        return index == 25u ? "Pikachu" : index == 550u ? "Basculin" : index == 479u ? "Rotom" : index == 201u ? "Unown" : "other";
    }
    if (arc == 2 && member == 244) {        /* a form's own line, a species' line has a space */
        return index == 1550u ? "Blue-Striped Form" : index == 550u ? "Red-Striped Form" : index == 479u ? "Rotom" : index == 1201u ? "One form" : " ";
    }
    if (arc == 2 && member == 190) {
        snprintf(s, sizeof s, "trainer %u", (unsigned)index);
        return s;
    }
    snprintf(s, sizeof s, arc == 2 && member == 198 ? "friend %u" : "", (unsigned)index);
    return s;
}

/* a/0/4/8 member 0: 4 bytes, then 0x1C a figure: drawn (2) and its sex (10);
 * a/0/9/2: a trainer's record, its class at 1. */
static char g_archive[16];

u32 bw_data_generation(void) { return 1; }
int bw_arc_open(BwArcFile *arc, const char *rel_path)
{
    (void)arc;
    snprintf(g_archive, sizeof g_archive, "%s", rel_path);
    return 0;
}
void bw_arc_close(BwArcFile *arc) { (void)arc; }
long bw_arc_member_size(BwArcFile *arc, u32 member)
{
    (void)arc;
    return strcmp(g_archive, "a/0/4/8") == 0 ? 4 + 0x1C * 200 : member == 12u || member == 228u ? 20 : -1;
}
long bw_arc_read_member(BwArcFile *arc, u32 member, void *dst, u32 size)
{
    u8 *d = dst;

    (void)arc;
    (void)member;
    memset(d, 0, size);
    if (strcmp(g_archive, "a/0/4/8") == 0) {
        d[4 + 63 * 0x1C + 2] = 1;               /* 63: a man (no word of ours, as 61) */
        d[4 + 61 * 0x1C + 2] = 1;
        d[4 + 61 * 0x1C + 10] = 1;              /* 61: a woman; 62 is not drawn */
    } else {
        d[1] = 7;
    }
    return (long)size;
}

u32 bw_dex_form_record(u32 species, u32 form) { return form * 1000u + species; }

/* Who says a line of a zone's messages. */
int wp_speaker(int zone, u32 msg, char *out, int cap)
{
    snprintf(out, (size_t)cap, "zone %d line %u", zone, (unsigned)msg);
    return 1;
}

/* ---- lines ----------------------------------------------------------- */

static void test_lines(void)
{
    AccLine l;
    char out[64], tiny[8];
    int i;

    acc_line_start(&l);
    acc_part(&l, "%s", "Potion");
    acc_part(&l, "%s", "");
    acc_part(&l, "%d", 3);
    acc_part(&l, "%s", "Restores 20 HP.");
    acc_position(&l, 2, 7);
    CHECK_TEXT("pieces, an empty one left out", l.s, "Potion, 3, Restores 20 HP. 2 of 7");
    acc_line_say(&l, ACC_NOW);
    CHECK_TEXT("a line is said once", said(), "[now] Potion, 3, Restores 20 HP. 2 of 7");
    acc_line_start(&l);
    acc_position(&l, 0, 7);
    acc_position(&l, 1, 0);
    CHECK_TEXT("no place, no piece", l.s, "");
    for (i = 0; i < 400; i++) {
        acc_part(&l, "%s", "abc");
    }
    BW_CHECK_EQ("a line too long ends in its buffer", l.n, (long)sizeof l.s - 1);

    CHECK_TEXT("a break is a space", acc_clean("It's  a\nflat-screen\ttelevision ", out, (int)sizeof out),
               "It's a flat-screen television");
    CHECK_TEXT("a word cut at a line's end", acc_clean("crea-\ntures", out, (int)sizeof out), "creatures");
    CHECK_TEXT("a dash before a capital stays", acc_clean("X-\nRay", out, (int)sizeof out), "X- Ray");
    CHECK_TEXT("the game's PKMN letters", acc_clean("\xE2\x92\x86\xE2\x92\x87 Center", out, (int)sizeof out),
               "Pok\xC3\xA9mon Center");
    CHECK_TEXT("never half a character", acc_clean("abcdef\xC3\xA9", tiny, (int)sizeof tiny), "abcdef");

    CHECK_TEXT("capitals as a word", acc_word("FIGHT", out, (int)sizeof out), "Fight");
    CHECK_TEXT("accents too", acc_word("POK\xC3\x89 BALLS", out, (int)sizeof out), "Pok\xC3\xA9 Balls");
    CHECK_TEXT("letters stay letters", acc_word("HP", out, (int)sizeof out), "HP");
    CHECK_TEXT("small letters stay", acc_word("Thunder Shock", out, (int)sizeof out), "Thunder Shock");

    CHECK_TEXT("gender", acc_gender(1), "female");
    CHECK_TEXT("no gender", acc_gender(2), "");
    CHECK_TEXT("condition", acc_condition(ACC_COND_BADLY_POISONED), "badly poisoned");
    CHECK_TEXT("no condition", acc_condition(ACC_COND_NONE), "");
    CHECK_TEXT("a condition that is none", acc_condition(99), "");
    acc_line_start(&l);
    acc_move_strength(&l, 1, 40, 100);
    CHECK_TEXT("a move", l.s, "physical, power 40, accuracy 100");
    acc_line_start(&l);
    acc_move_strength(&l, 0, 0, 0);
    CHECK_TEXT("a move without power", l.s, "status");
}

/* ---- pages ------------------------------------------------------------ */

/* The game's records, as far as message.c reads them: a Strbuf (length at 2,
 * characters at 8) and a printer (state, window, task, cursor). */
static struct { u16 head[4], text[64]; } g_text;
static u32 g_printer[8];

#define WAIT 0xF000u, 0xBE01u, 0

static void put(const char *s, u16 *at, int *n)
{
    while (*s != '\0') {
        at[(*n)++] = *s == '\n' ? 0xFFFEu : (u16)*s;
        s++;
    }
}

static void start(const char *one, const char *two)
{
    static const u16 wait[3] = { WAIT };
    int n = 0;

    memset(&g_text, 0, sizeof g_text);
    put(one, g_text.text, &n);
    if (two != NULL) {
        memcpy(g_text.text + n, wait, sizeof wait);
        n += 3;
        put(two, g_text.text, &n);
    }
    g_text.text[n] = 0xFFFFu;
    g_text.head[1] = (u16)n;
    memset(g_printer, 0, sizeof g_printer);
    g_printer[2] = 0x100u;                      /* its window */
    g_printer[4] = 0x200u;                      /* its task */
    g_printer[5] = (u32)(uintptr_t)g_text.text; /* its cursor */
    g_frame++;
    acc_text_started(g_printer, (const void *)(uintptr_t)0x100u, &g_text);
}

static int take(const AccMessage *m)
{
    return strcmp(m->text, "taken") == 0;
}

static void test_pages(void)
{
    start("Hello\nthere!", "Next page.");
    CHECK_TEXT("the first page as it starts", said(), "[queue] Hello there!");
    acc_text_started(g_printer, (const void *)(uintptr_t)0x100u, &g_text);
    CHECK_TEXT("the same start heard twice", said(), "");
    acc_message_frame();
    CHECK_TEXT("nothing while it types", said(), "");
    g_printer[0] = 1u;                          /* waits for a button, on the next page */
    g_printer[5] += 2u * (12u + 3u);
    acc_message_frame();
    acc_message_frame();
    CHECK_TEXT("nothing while it waits", said(), "");
    g_printer[0] = 0u;
    acc_message_frame();
    CHECK_TEXT("the page the player turned to", said(), "[now] Next page.");
    CHECK_TEXT("kept for hearing it again", acc_message_last(), "Next page.");
    BW_CHECK_EQ("two pages", acc_message_count(), 2);

    start("One.", "Two.");
    (void)said();
    g_printer[0] = 1u;
    g_printer[5] += 2u * 7u;
    acc_message_frame();
    g_printer[4] = 0x300u;                      /* freed, its memory another's */
    g_printer[0] = 0u;
    acc_message_frame();
    CHECK_TEXT("a printer that is gone", said(), "");

    g_battle = 1;
    start("A hit!", "It fainted!");
    g_printer[0] = 1u;
    g_printer[5] += 2u * 9u;
    acc_message_frame();
    g_printer[0] = 0u;
    acc_message_frame();
    CHECK_TEXT("a battle's lines wait their turn", said(), "[queue] A hit! | [queue] It fainted!");
    g_battle = 0;

    acc_message_taker(take);
    start("taken", NULL);
    CHECK_TEXT("a reader took it", said(), "");
    g_on = 0;
    start("Hello", NULL);
    CHECK_TEXT("speech off: nothing", said(), "");
    g_on = 1;
}

/* What a picture shows beside the name. */
static const char *kind(const char *name, int species, int form)
{
    static AccLine l;

    acc_line_start(&l);
    acc_part(&l, "%s", name);
    acc_kind(&l, name, species, form);
    return l.s;
}

static void test_kind(void)
{
    CHECK_TEXT("a name that is the species", kind("Pikachu", 25, 0), "Pikachu");
    CHECK_TEXT("in an older game's capitals", kind("PIKACHU", 25, 0), "PIKACHU");
    CHECK_TEXT("a nickname", kind("Sparky", 25, 0), "Sparky, Pikachu");
    CHECK_TEXT("a form", kind("Basculin", 550, 1), "Basculin, Blue-Striped Form");
    CHECK_TEXT("the first of several too", kind("Finn", 550, 0), "Finn, Basculin, Red-Striped Form");
    CHECK_TEXT("a form with the species' name", kind("Rotom", 479, 0), "Rotom");
    CHECK_TEXT("a letter", kind("Unown", 201, 1), "Unown, B");
    CHECK_TEXT("not read", kind("X", 0, 0), "X");
}

/* ---- names ------------------------------------------------------------ */

static void test_names(void)
{
    char out[64], clean[64];

    BW_CHECK_EQ("a nurse is a person", wn_object(78, out, (int)sizeof out), WN_PERSON);
    CHECK_TEXT("by her look", out, "nurse");
    BW_CHECK_EQ("a boulder", wn_object(0x2003, out, (int)sizeof out), WN_BOULDER);
    BW_CHECK_EQ("a friend", wn_object(7, out, (int)sizeof out), WN_PERSON);
    CHECK_TEXT("by the game's own name", out, "friend 1");
    BW_CHECK_EQ("a figure with no word", wn_object(63, out, (int)sizeof out), WN_PERSON);
    CHECK_TEXT("a man", out, "man");
    (void)wn_object(61, out, (int)sizeof out);
    CHECK_TEXT("a woman", out, "woman");
    BW_CHECK_EQ("a ball", wn_object(110, out, (int)sizeof out), WN_ITEM);
    CHECK_TEXT("is an item", out, "item");
    BW_CHECK_EQ("a Foongus that looks like one", wn_object(210, out, (int)sizeof out), WN_ITEM);
    CHECK_TEXT("is an item too", out, "item");
    BW_CHECK_EQ("a Pokemon", wn_object(111, out, (int)sizeof out), WN_POKEMON);
    CHECK_TEXT("by its species", out, "Pikachu");
    BW_CHECK_EQ("one nobody can name", wn_object(0x1500, out, (int)sizeof out), WN_POKEMON);
    CHECK_TEXT("is a Pokemon", out, "Pok\xC3\xA9mon");
    BW_CHECK_EQ("not drawn, not told", wn_object(62, out, (int)sizeof out), WN_NOTHING);
    BW_CHECK_EQ("no trainer's script", wn_trainer(100, out, (int)sizeof out), 0);
    BW_CHECK_EQ("a trainer", wn_trainer(3012, out, (int)sizeof out), 1);
    CHECK_TEXT("by the class", acc_clean(out, clean, (int)sizeof clean), "Pok\xC3\xA9mon Ranger");
    BW_CHECK_EQ("the second of a pair", wn_trainer(5012, out, (int)sizeof out), 1);
}

/* The people of the story, who have their name from the start (world_cast.c). */
static void test_cast(void)
{
    char out[64];

    BW_CHECK_EQ("Iris", wn_character(38, 2, 92, out, (int)sizeof out), 1);
    CHECK_TEXT("by the Trainers' names", out, "trainer 132");
    BW_CHECK_EQ("a Sage", wn_character(197, 5, 188, out, (int)sizeof out), 1);
    CHECK_TEXT("by who speaks in Castelia", out, "zone 56 line 2");
    BW_CHECK_EQ("the Shadow Triad", wn_character(113, 10, 182, out, (int)sizeof out), 1);
    CHECK_TEXT("by our word", out, "Shadow Triad");
    BW_CHECK_EQ("one of the Elite Four", wn_character(140, 0, 93, out, (int)sizeof out), 1);
    CHECK_TEXT("with the title", out, "\xE2\x92\x86\xE2\x92\x87 Ranger trainer 228");

    BW_CHECK_EQ("the scientist of Striaton", wn_character(9, 3, 74, out, (int)sizeof out), 1);
    BW_CHECK_EQ("the same, put there by a script", wn_character(152, 251, 74, out, (int)sizeof out), 1);
    BW_CHECK_EQ("no other scientist there", wn_character(9, 4, 74, out, (int)sizeof out), 0);
    BW_CHECK_EQ("nor elsewhere", wn_character(17, 3, 74, out, (int)sizeof out), 0);
    BW_CHECK_EQ("a mother", wn_character(392, 1, 26, out, (int)sizeof out), 1);
    CHECK_TEXT("by who speaks at home", out, "zone 392 line 7");
    BW_CHECK_EQ("no other woman of her look", wn_character(393, 1, 26, out, (int)sizeof out), 0);
}

/* A screen's lines, read one at a time (lines.c). */
static void two_sections(void)
{
    acc_lines_add("Snivy, level 5");
    acc_lines_section("Stats");
    acc_part(acc_lines_each(), "HP 20 of 20");
    acc_part(acc_lines_each(), "Sp. Atk 14. Lv. 5 to 6. It is fast. Very.");
    acc_position(acc_lines_each(), 1, 4);
    acc_lines_add("%s", "");
    acc_lines_section("Moves");
    acc_lines_add("Tackle");
}

static void test_reader(void)
{
    (void)said();
    acc_lines_reset();
    acc_lines_step(two_sections, -1);
    CHECK_TEXT("up at the start: the first", said(), "[now] Snivy, level 5, 1 of 7");
    acc_lines_step(two_sections, 1);
    CHECK_TEXT("a piece is a line", said(), "[now] HP 20 of 20, 2 of 7");
    acc_lines_step(two_sections, 1);
    CHECK_TEXT("a sentence is a line, Sp. ends none", said(), "[now] Sp. Atk 14. 3 of 7");
    acc_lines_jump(two_sections, 1);
    CHECK_TEXT("the next section", said(), "[now] Moves: Tackle, 7 of 7");
    acc_lines_jump(two_sections, 1);
    CHECK_TEXT("the last one again", said(), "[now] Moves: Tackle, 7 of 7");
    acc_lines_step(two_sections, 1);
    CHECK_TEXT("the end does not wrap", said(), "[now] Tackle, 7 of 7");
    acc_lines_jump(two_sections, -1);
    CHECK_TEXT("the section before", said(), "[now] Stats: HP 20 of 20, 2 of 7");
    acc_lines_heard(ACC_NOW, "something new");
    acc_lines_step(two_sections, 1);
    CHECK_TEXT("a new focus starts over", said(), "[now] Snivy, level 5, 1 of 7");
    /* a screen that gives none: what it said last, without its place */
    acc_lines_heard(ACC_NOW, "Potion, 3. Restores HP. 2 of 7");
    acc_lines_heard(ACC_QUEUE, "Yes, 1 of 2");
    acc_lines_step(NULL, 1);
    CHECK_TEXT("what was said", said(), "[now] Potion, 3. 1 of 3");
    acc_lines_step(NULL, 1);
    CHECK_TEXT("without its place", said(), "[now] Restores HP. 2 of 3");
    acc_lines_step(NULL, 1);
    CHECK_TEXT("and after it", said(), "[now] Yes, 3 of 3");
    acc_lines_heard(ACC_QUEUE, "Really?");
    acc_lines_screen("Really?");
    acc_lines_heard(ACC_QUEUE, "No, 2 of 2");
    acc_lines_step(NULL, 1);
    CHECK_TEXT("a question over an answer", said(), "[now] Really? 1 of 2");
    acc_lines_screen("Really?");
    acc_lines_step(NULL, 1);
    CHECK_TEXT("another screen: nothing yet", said(), "");
}

int main(void)
{
    test_reader();
    test_lines();
    if (sizeof(void *) == 4) {
        test_pages();           /* the game's records hold four-byte pointers */
    }
    test_kind();
    test_names();
    test_cast();
    BW_REPORT("test_access_words");
}
