/*
 * tests/test_egg_repair.c -- the Bad Egg of the binding move fault is told
 * from every other record (sdk/egg_repair.h), and what it kept is read.
 * The record is the one of the first report (Spanish Black, 0.2.9: a
 * Pansage, Exp 2070, Cut, Leer, Lick, Vine Whip).  The species worked out
 * and the Pokemon made are checked in runs of the game.
 */
#include <stdio.h>
#include <string.h>

#include "port_test.h"
#include "egg_repair.h"

static const char k_report[] =
    "00000000040019d0"
    "168cd4087a5a2186a593cb9ad5840a9eea4bedba45a6282443fcb815ea1c7b0c"
    "0d1eeff16fddc39fbbae82d50a9d010167d095a2f2eb96fef4499e58586c7b38"
    "5fe837594139c82cae3715f56e591fbabf9dfc050433ebce80deb1729722ef18"
    "3a84392a21229d0b4d61305344bc22ec2327e483bb5042e188427164b3435b2f";

static u8 rec[0x88];

static void load(void)
{
    u32 i;

    for (i = 0; i < sizeof rec; i++) {
        unsigned v = 0;

        sscanf(k_report + i * 2u, "%2x", &v);
        rec[i] = (u8)v;
    }
}

static u16 get16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static void put16(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

/* The record with one of its unmasked halfwords changed (xor), masked
 * again under the checksum that then holds. */
static void change(u32 word, u32 bits)
{
    u16 w[0x40];
    u32 s = get16(rec + 6), sum = 0, i;

    for (i = 0; i < 0x40u; i++) {
        s = s * 0x41C64E6Du + 0x6073u;
        w[i] = (u16)(get16(rec + 8 + i * 2u) ^ (s >> 16));
    }
    w[word] ^= (u16)bits;
    for (i = 0; i < 0x40u; i++) {
        sum += w[i];
    }
    put16(rec + 6, sum & 0xFFFFu);
    s = sum & 0xFFFFu;
    for (i = 0; i < 0x40u; i++) {
        s = s * 0x41C64E6Du + 0x6073u;
        put16(rec + 8 + i * 2u, w[i] ^ (s >> 16));
    }
}

int main(void)
{
    BwZeroEgg egg;
    u8 empty[0x88];

    printf("the reported record\n");
    load();
    memset(&egg, 0xEE, sizeof egg);
    BW_CHECK_EQ("is one", bw_zero_egg_read(rec, &egg), 1);
    BW_CHECK_EQ("Exp", egg.exp, 2070u);
    BW_CHECK_EQ("item", egg.item, 0);
    BW_CHECK_EQ("move 1", egg.moves[0], 15);
    BW_CHECK_EQ("move 2", egg.moves[1], 43);
    BW_CHECK_EQ("move 3", egg.moves[2], 122);
    BW_CHECK_EQ("move 4", egg.moves[3], 22);
    BW_CHECK_EQ("PP 1", egg.pp[0], 29);
    BW_CHECK_EQ("PP 2", egg.pp[1], 30);
    BW_CHECK_EQ("PP 3", egg.pp[2], 30);
    BW_CHECK_EQ("PP 4", egg.pp[3], 13);
    BW_CHECK_EQ("PP Ups", egg.pp_ups[0] | egg.pp_ups[1] | egg.pp_ups[2] | egg.pp_ups[3], 0);
    BW_CHECK_EQ("form", egg.form, 0);
    BW_CHECK_EQ("no out", bw_zero_egg_read(rec, NULL), 1);

    printf("what play changes after the battle\n");
    change(6, 0x000F);          /* the steps counted down in the friendship byte */
    BW_CHECK_EQ("other egg steps", bw_zero_egg_read(rec, &egg), 1);
    change(28, 0x0006);         /* the gender bits */
    BW_CHECK_EQ("other gender bits", bw_zero_egg_read(rec, &egg), 1);
    change(7, 0x003F);          /* the Box's markings */
    BW_CHECK_EQ("markings", bw_zero_egg_read(rec, &egg), 1);
    BW_CHECK_EQ("the moves stay", egg.moves[3], 22);
    change(8, 0x0300);          /* a win after the trap: the Attack effort value from 252 to 255 (a player's save) */
    BW_CHECK_EQ("effort values of a win", bw_zero_egg_read(rec, &egg), 1);
    change(10, 0x0002);         /* and Sp. Atk from 94 to 92, which nothing does */
    BW_CHECK_EQ("effort values under the record's", bw_zero_egg_read(rec, NULL), 0);
    change(10, 0x0002);
    rec[4] &= (u8)~4u;          /* the Bad Egg flag is not what it is known by */
    BW_CHECK_EQ("without the flag", bw_zero_egg_read(rec, NULL), 1);

    printf("other records\n");
    memset(empty, 0, sizeof empty);
    BW_CHECK_EQ("an empty slot", bw_zero_egg_read(empty, NULL), 0);
    BW_CHECK_EQ("no record", bw_zero_egg_read(NULL, NULL), 0);
    load();
    rec[0] = 1;                 /* a personality value */
    BW_CHECK_EQ("a Pokemon", bw_zero_egg_read(rec, NULL), 0);
    load();
    rec[40] ^= 1;               /* damaged: the checksum fails */
    BW_CHECK_EQ("a damaged record", bw_zero_egg_read(rec, NULL), 0);
    load();
    change(0, 511);             /* a species */
    BW_CHECK_EQ("a species", bw_zero_egg_read(rec, NULL), 0);
    load();
    change(8, 0xFC33);          /* no effort values, as a Pokemon just met */
    BW_CHECK_EQ("other effort values", bw_zero_egg_read(rec, NULL), 0);
    load();
    change(11, 0x0001);         /* a contest value */
    BW_CHECK_EQ("other contest values", bw_zero_egg_read(rec, NULL), 0);
    load();
    change(24, 0x0001);         /* an individual value */
    BW_CHECK_EQ("other individual values", bw_zero_egg_read(rec, NULL), 0);
    load();
    change(16, 15);             /* no first move */
    BW_CHECK_EQ("no move", bw_zero_egg_read(rec, NULL), 0);
    BW_REPORT("test_egg_repair");
}
