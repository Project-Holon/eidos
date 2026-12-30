/*
 * games/bw2/ui/sets/access/name_words.c -- the ready messages of the name entry
 * (sets/input/ready_names.c) in the speech's first line (front_name.c).
 */
#include <string.h>

#include "access.h"
#include "name.h"
#include "theme_pages.h"
#include "ui_lang.h"

void acc_ready_messages(AccLine *l, void *w, void *args);

/* "S: Message, Hello!, Thanks!, Awesome!" */
void acc_ready_messages(AccLine *l, void *w, void *args)
{
    char word[UI_NAME_READY][UI_NAME_READY_MAX];
    NameState s;
    int i, n;

    memset(&s, 0, sizeof s);
    s.w = w;
    s.args = args;
    n = namein_ready(&s, word);
    for (i = 0; i < n; i++) {
        if (i == 0) {
            acc_part(l, "%s: %s", acc_keys("{X}"), ui_tr("Message"));
        }
        acc_part(l, "%s", word[i]);
    }
}
