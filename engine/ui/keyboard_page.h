/* engine/ui/keyboard_page.h -- eidos' own keyboard as a style's page (keyboard_page.c). */
#ifndef EIDOS_UI_KEYBOARD_PAGE_H
#define EIDOS_UI_KEYBOARD_PAGE_H

/* Draws it and takes the pointer; the caller has the style asked (UiThemePages.keyboard) and types what the PC's
 * keyboard sends. */
void keyboard_page(EidosUiCtx *c, const EidosUiFrame *in);

#endif
