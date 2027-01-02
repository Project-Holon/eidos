/*
 * games/bw2/cartridge_check.h -- the first words of the functions that answer
 * the game's cartridge check (cartridge_check.c says why they are needed).
 */
#ifndef EIDOS_GAMES_BW2_CARTRIDGE_CHECK_H
#define EIDOS_GAMES_BW2_CARTRIDGE_CHECK_H

#if defined(__i386__) && defined(__GNUC__)
/*
 * The 37 words.  Word n is turned right by 37 - n bits and all are folded
 * with exclusive or.
 *   word 0      jmp +126, to word 32
 *   word 1      cancels word 0 (word 0 turned right by one bit)
 *   word 32     jmp +18, behind word 36
 *   word 36     the rest of the sum
 */
#define FOLDED_WORDS(target, ...)                        \
    __asm__(".long 0x00007EEB, 0x80003F75\n\t"           \
            ".fill 30, 4, 0\n\t"                         \
            ".long 0x000012EB, 0, 0, 0\n\t"              \
            ".long 0x8EEB5083\n\t"                       \
            "jmp _" #target)
#define FOLDED_ENTRY __attribute__((naked, aligned(16)))
#else
/* No words before the code: the game reads them from bw2_code_words
 * (tools/dsaddr.py, BW_CODE_WORDS). */
#define FOLDED_WORDS(target, ...) return target(__VA_ARGS__)
#define FOLDED_ENTRY
void *bw2_check_overlay165(void *(*done)(void *arg0, void *arg1), void *arg0, void *arg1);
#ifndef BW_CODE_WORDS
#error "this processor's build does not say where the entry words are (games/bw2/wasm.cmake)"
#endif
#endif

#endif
