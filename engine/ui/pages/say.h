/*
 * engine/ui/pages/say.h -- what is said on a page, with its answers: a part
 * inside other pages' models (theme_pages.h).  The field's own talk is
 * UiFieldTalk, which has the same parts.
 */
#ifndef EIDOS_UI_PAGES_SAY_H
#define EIDOS_UI_PAGES_SAY_H

/* One window of the game or of eidos, not both.  `words` in UTF-8, '\n' between two lines; a theme breaks a longer
 * line itself. */
typedef struct UiSay {
    UiSaid said;                /* the game's window as it prints it now; text NULL: `words` is said */
    const char *words;          /* "": nothing                                 */
    UiAnswers ask;              /* n 0: nothing is asked                       */
    int top;                    /* out: the first row it covers at the foot, the canvas's height when nothing is said */
} UiSay;

#endif
