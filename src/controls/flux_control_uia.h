#ifndef FLUX_CONTROL_UIA_H
#define FLUX_CONTROL_UIA_H

#include "fluxent/flux_node_store.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct FluxUiaTextView;

enum
{
	FLUX_UIA_SEL_SELECT = 0,
	FLUX_UIA_SEL_ADD    = 1,
	FLUX_UIA_SEL_REMOVE = 2,
};

enum
{
	FLUX_UIA_SEL_MULTIPLE = 1u << 0,
	FLUX_UIA_SEL_REQUIRED = 1u << 1,
	FLUX_UIA_SEL_EACH     = 1u << 2,
};

int         flux_expander_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_expander_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_combo_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_combo_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_split_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_split_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_dropdown_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_dropdown_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_menubar_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_menubar_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_tree_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_tree_uiatoggle(FluxStore *store, XentNodeId node);
int         flux_nav_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_nav_uiatoggle(FluxStore *store, XentNodeId node);
unsigned    flux_nav_uialive(FluxStore *store, XentNodeId node);
int         flux_cmdbar_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_cmdbar_uiatoggle(FluxStore *store, XentNodeId node);

bool        flux_radio_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_list_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_list_uiaselect(FluxStore *store, XentNodeId node, int op);
unsigned    flux_list_uiamode(FluxStore *store, XentNodeId node);
int         flux_list_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_list_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
bool        flux_list_uiasubselected(FluxStore *store, XentNodeId node, int sub);
bool        flux_list_uiasubselect(FluxStore *store, XentNodeId node, int sub, int op);
void        flux_list_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
void        flux_listitem_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
int         flux_list_uiacount(FluxStore *store, XentNodeId node);
bool        flux_slider_uiarange(FluxStore *store, XentNodeId id, double *value, double *min, double *max);
void        flux_slider_uiaset(FluxStore *store, XentNodeId id, double value);
bool        flux_text_uiaview(FluxStore *store, XentNodeId node, struct FluxUiaTextView *out);
void        flux_text_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
void        flux_text_uiaselect(FluxStore *store, XentNodeId node, uint32_t start, uint32_t end);
bool        flux_textbox_uiaview(FluxStore *store, XentNodeId node, struct FluxUiaTextView *out);
void        flux_textbox_uiaselect(FluxStore *store, XentNodeId node, uint32_t start, uint32_t end);
void        flux_textbox_uiareveal(FluxStore *store, XentNodeId node, uint32_t start, uint32_t end);
void        flux_list_uiaflatten(FluxStore *store, XentNodeId list);
XentNodeId  flux_list_uiascroller(FluxStore *store, XentNodeId node);
void        flux_uia_namecopy(char const *src, char *out, size_t size);
int         flux_looping_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
void        flux_looping_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
void        flux_loopitem_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_looping_uiasubselected(FluxStore *store, XentNodeId node, int sub);
bool        flux_looping_uiasubselect(FluxStore *store, XentNodeId node, int sub, int op);
void        flux_looping_uiascrollto(FluxStore *store, XentNodeId node, int sub);
int         flux_looping_uiacount(FluxStore *store, XentNodeId node);
int         flux_looping_uiaindex(FluxStore *store, XentNodeId node, XentNodeId child);
XentNodeId  flux_looping_uiarealized(FluxStore *store, XentNodeId node, int sub);
bool        flux_looping_uiascrollinfo(FluxStore *store, XentNodeId node, double *percent, double *view);
void        flux_looping_uiascrollby(FluxStore *store, XentNodeId node, int items);
bool        flux_looping_uiascrollset(FluxStore *store, XentNodeId node, double percent);
int         flux_list_uiaindex(FluxStore *store, XentNodeId node, XentNodeId child);
XentNodeId  flux_list_uiarealized(FluxStore *store, XentNodeId node, int sub);
bool        flux_tree_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_tree_uiaselect(FluxStore *store, XentNodeId node, int op);
unsigned    flux_tree_uiamode(FluxStore *store, XentNodeId node);
int         flux_tree_uiacount(FluxStore *store, XentNodeId node);
XentNodeId  flux_tree_uiarealized(FluxStore *store, XentNodeId node, int sub);
int         flux_tree_uiaindex(FluxStore *store, XentNodeId node, XentNodeId child);
int         flux_tree_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
void        flux_tree_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
void        flux_tree_uiarealize(FluxStore *store, XentNodeId node, int sub);
XentNodeId  flux_tree_uiascroller(FluxStore *store, XentNodeId node);
bool        flux_segmented_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_segmented_uiaselect(FluxStore *store, XentNodeId node, int op);
unsigned    flux_segmented_uiamode(FluxStore *store, XentNodeId node);
void        flux_segmented_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
void        flux_settings_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_selector_uiaselected(FluxStore *store, XentNodeId node);
void        flux_selector_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_looping_uiaselected(FluxStore *store, XentNodeId node);
unsigned    flux_splitpane_uialive(FluxStore *store, XentNodeId node);
void        flux_avatar_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_loopitem_uiaconcealed(FluxStore *store, XentNodeId node);
bool        flux_splitview_uiaadmits(FluxStore *store, XentNodeId node, XentNodeId child);
int         flux_titlebar_uiaheads(FluxStore *store, XentNodeId node);
int         flux_titlebar_uiabefore(FluxStore *store, XentNodeId node, XentNodeId child);
int         flux_titlebar_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_titlebar_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
void        flux_titlebar_uiasubname(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
bool        flux_titlebar_uiaenabled(FluxStore *store, XentNodeId node, int sub);
bool        flux_titlebar_uiafocusable(FluxStore *store, XentNodeId node, int sub);
bool        flux_titlebar_uiafocused(FluxStore *store, XentNodeId node, int sub);
void        flux_titlebar_uiafocus(FluxStore *store, XentNodeId node, int sub);
bool        flux_titlebar_uiainvoke(FluxStore *store, XentNodeId node, int sub);
void        flux_titlebar_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);

int         flux_slider_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_slider_uiaspan(FluxStore *store, XentNodeId node, int *first, int *last);
bool        flux_slider_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
void        flux_slider_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
bool        flux_slider_uiafocused(FluxStore *store, XentNodeId node, int sub);
void        flux_slider_uiafocus(FluxStore *store, XentNodeId node, int sub);
int         flux_slider_uiaorient(FluxStore *store, XentNodeId node);
void        flux_slider_uiasteps(FluxStore *store, XentNodeId node, double *small_step, double *large_step);
void        flux_scrollbar_uiasteps(FluxStore *store, XentNodeId id, double *small_step, double *large_step);
void        flux_progress_uiasteps(FluxStore *store, XentNodeId node, double *small_step, double *large_step);
void        flux_ring_uiasteps(FluxStore *store, XentNodeId node, double *small_step, double *large_step);
int         flux_scrollbar_uiaorient(FluxStore *store, XentNodeId id);
bool        flux_listitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
unsigned    flux_list_uialive(FluxStore *store, XentNodeId node);
unsigned    flux_listitem_uialive(FluxStore *store, XentNodeId node);
bool        flux_listitem_uiainvoke(FluxStore *store, XentNodeId node);
unsigned    flux_tree_uialive(FluxStore *store, XentNodeId node);
unsigned    flux_treeitem_uialive(FluxStore *store, XentNodeId node);
bool        flux_treeitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_comboitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_suggestitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_navitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_tabitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_appbar_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
bool        flux_appbar_uiaconcealed(FluxStore *store, XentNodeId node);
int         flux_appbar_uiaexpand(FluxStore *store, XentNodeId node);
void        flux_appbar_uiatoggle(FluxStore *store, XentNodeId node);
unsigned    flux_appbar_uialive(FluxStore *store, XentNodeId node);
bool        flux_cmdmore_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level);
unsigned    flux_cmdbar_uialive(FluxStore *store, XentNodeId node);
void        flux_cmdmore_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_infobar_uiaconcealed(FluxStore *store, XentNodeId node);
XentNodeId  flux_picker_uiadelegate(FluxStore *store, XentNodeId node);
void        flux_picker_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_colitem_uiainvoke(FluxStore *store, XentNodeId node);
unsigned    flux_colitem_uialive(FluxStore *store, XentNodeId node);
int         flux_infobar_uiaheads(FluxStore *store, XentNodeId node);
int         flux_infobar_uiabefore(FluxStore *store, XentNodeId node, XentNodeId child);
int         flux_infobar_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_infobar_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
void        flux_infobar_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
bool        flux_infobar_uiafocused(FluxStore *store, XentNodeId node, int sub);
bool        flux_infobar_uiainvoke(FluxStore *store, XentNodeId node, int sub);
bool        flux_calendar_uiatext(FluxStore *store, XentNodeId node, int sub, struct FluxUiaTextView *out);
bool        flux_infobar_uiatext(FluxStore *store, XentNodeId node, int sub, struct FluxUiaTextView *out);
int         flux_number_uiaheads(FluxStore *store, XentNodeId node);
int         flux_number_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_number_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
void        flux_number_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
void        flux_number_uiapeername(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_number_uiafocused(FluxStore *store, XentNodeId node, int sub);
bool        flux_number_uiaenabled(FluxStore *store, XentNodeId node, int sub);
bool        flux_number_uiainvoke(FluxStore *store, XentNodeId node, int sub);
void        flux_number_uiasettext(FluxStore *store, XentNodeId node, char const *text);
void        flux_number_uiasteps(FluxStore *store, XentNodeId node, double *small_step, double *large_step);
bool        flux_suggest_uiainvoke(FluxStore *store, XentNodeId node);
XentNodeId  flux_suggest_uiacontrols(FluxStore *store, XentNodeId box);
void        flux_suggest_uiaboxname(FluxStore *store, XentNodeId box, char *out, size_t size);
void        flux_textbox_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
void        flux_combo_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
bool        flux_suggestitem_uiainvoke(FluxStore *store, XentNodeId node);
void        flux_pips_uianame(FluxStore *store, XentNodeId node, char *out, size_t size);
char const *flux_rating_uiavalue(FluxStore *store, XentNodeId id);
void        flux_rating_uiasettext(FluxStore *store, XentNodeId id, char const *text);
void        flux_rating_uiasetrange(FluxStore *store, XentNodeId id, double value);
bool        flux_rating_uiarange(FluxStore *store, XentNodeId id, double *value, double *lo, double *hi);
bool        flux_rating_uiareadonly(FluxStore *store, XentNodeId id);
void        flux_rating_uiasteps(FluxStore *store, XentNodeId id, double *small_step, double *large_step);
XentNodeId  flux_colorpicker_uiadelegate(FluxStore *store, XentNodeId node);

int         flux_calendar_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns);
bool        flux_calendar_uiaspan(FluxStore *store, XentNodeId node, int *first, int *last);
bool        flux_calendar_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect);
void        flux_calendar_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size);
bool        flux_calendar_uiafocused(FluxStore *store, XentNodeId node, int sub);
void        flux_calendar_uiafocus(FluxStore *store, XentNodeId node, int sub);
bool        flux_calendar_uiaenabled(FluxStore *store, XentNodeId node, int sub);
bool        flux_calendar_uiainvoke(FluxStore *store, XentNodeId node, int sub);
bool        flux_calendar_uiaselected(FluxStore *store, XentNodeId node, int sub);
bool        flux_calendar_uiaselect(FluxStore *store, XentNodeId node, int sub, int op);
unsigned    flux_calendar_uiamode(FluxStore *store, XentNodeId node);
int         flux_calendar_uiaheads(FluxStore *store, XentNodeId node);
bool        flux_calendar_uiagrid(FluxStore *store, XentNodeId node, int *rows, int *cols);
bool        flux_calendar_uiacell(FluxStore *store, XentNodeId node, int sub, int *row, int *col);
int         flux_calendar_uiarowhead(FluxStore *store, XentNodeId node, int sub);
void        flux_calendar_uiascroll(FluxStore *store, XentNodeId node, int sub);
char const *flux_calendar_uiavalue(FluxStore *store, XentNodeId node);
bool        flux_comboitem_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_comboitem_uiaselect(FluxStore *store, XentNodeId node, int op);
bool        flux_suggestitem_uiaselected(FluxStore *store, XentNodeId node);
bool        flux_suggestitem_uiaselect(FluxStore *store, XentNodeId node, int op);
bool        flux_menu_wheel(FluxStore *store, XentNodeId node, float delta, float *remaining);

#endif
