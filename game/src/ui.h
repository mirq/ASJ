/* ASJ - menu view and widgets. One 320x256 4bpp view (single buffered,
 * redrawn only on change), dark palette, copper gradient behind colour 0.
 * Screens (menu.h) draw with these helpers. */
#ifndef _ASJ_UI_H_
#define _ASJ_UI_H_

#include <ace/types.h>
#include <ace/utils/bitmap.h>
#include <ace/utils/extview.h>

#define UI_W 320
#define UI_H 256

// Menu palette (dark, user 2026-12-10)
#define UIC_BG 0       // copper gradient
#define UIC_TEXT 1     // ice blue
#define UIC_ACCENT 2   // orange
#define UIC_DIM 3      // slate
#define UIC_PANEL 4    // dark panel
#define UIC_SEL 5      // selection bar
#define UIC_BORDER 6
#define UIC_WHITE 7
#define UIC_GOLD 8
#define UIC_SILVER 9
#define UIC_BRONZE 10
#define UIC_RED 11
#define UIC_GREEN 12
#define UIC_BLUE 13
#define UIC_BLACK 14
#define UIC_YELLOW 15

#define UI_FONT_H 9    // small font cell (caps in rows 3..7)
#define UI_BIG_H 18
#define UI_ROW_H 11    // list row pitch

void uiCreate(void);          // view + fonts' text buffer (call with the OS on)
void uiDestroy(void);
void uiLoad(void);            // show the menu view (sprites off)
tVPort *uiVPort(void);
tView *uiView(void);
tBitMap *uiBm(void);
void uiFrameEnd(void);        // per loop: copper + wait for the end of the view

// Drawing (screen coordinates; all clip / guard zero widths)
void uiClear(void);
void uiBackdrop(void);        // mountains silhouette at the bottom
void uiRect(WORD x, WORD y, WORD w, WORD h, UBYTE ubCol);
void uiPanel(WORD x, WORD y, WORD w, WORD h);   // panel + border
UWORD uiTextWidth(const char *sz, UBYTE isBig);
// Draws text (sanitised copy; '\n' = next line). Returns the width.
UWORD uiText(WORD x, WORD y, const char *sz, UBYTE ubCol);
UWORD uiTextBig(WORD x, WORD y, const char *sz, UBYTE ubCol);
void uiTextC(WORD cx, WORD y, const char *sz, UBYTE ubCol, UBYTE isBig);
void uiTextR(WORD rx, WORD y, const char *sz, UBYTE ubCol);
// Word-wraps sz into the box (small font); returns the rows used
UBYTE uiTextWrap(WORD x, WORD y, WORD w, const char *sz, UBYTE ubCol);
// Screen title (big font, centred) + accent rule; footer hint line
void uiTitle(const char *sz);
void uiFooter(const char *sz);
// 12x8 flag of a nation code ("POL", "GER", ...); unknown = grey box
void uiFlag(WORD x, WORD y, const char *szNation);

// Input: keys (arrows, Return, Space, Esc, Backspace), joystick port 2
// (fire = OK, fire 2 = back), mouse (move = up / down / left / right,
// left button = OK, right = back). Held directions auto-repeat.
typedef enum tUiEv {
	UI_NONE, UI_UP, UI_DOWN, UI_LEFT, UI_RIGHT, UI_OK, UI_BACK
} tUiEv;
tUiEv uiPoll(void);
void uiInputReset(void);

// Vertical list with an optional right-aligned value per row
#define UI_LIST_MAX 64
#define UI_ITEM_DISABLED 1
#define UI_ITEM_ACCENT 2       // drawn in the accent colour
typedef struct tUiList {
	UBYTE ubCount, ubSel, ubTop, ubVisible;
	WORD wX, wY, wW;
	const char *pText[UI_LIST_MAX];
	const char *pValue[UI_LIST_MAX];
	UBYTE pFlags[UI_LIST_MAX];
	UBYTE pTag[UI_LIST_MAX];    // caller's id per row
} tUiList;

void uiListInit(tUiList *pL, WORD wX, WORD wY, WORD wW, UBYTE ubVisible);
UBYTE uiListAdd(tUiList *pL, const char *szText, const char *szValue, UBYTE ubFlags, UBYTE ubTag);
void uiListDraw(const tUiList *pL);
void uiListDrawRow(const tUiList *pL, UBYTE ubIdx);
// Moves the selection on UP / DOWN (skips disabled rows, scrolls, redraws)
// and returns UI_NONE for those; returns the other events to the caller
// (UI_OK only on an enabled row).
tUiEv uiListInput(tUiList *pL, tUiEv eEv);
static inline UBYTE uiListTag(const tUiList *pL) {
	return pL->pTag[pL->ubSel];
}

#endif // _ASJ_UI_H_
