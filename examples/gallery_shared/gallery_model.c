#include "gallery_model.h"

#include <fluxent/flux_window.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

static bool settings_path(wchar_t *buf, size_t cap) {
	wchar_t const *base = _wgetenv(L"LOCALAPPDATA");
	return base && base [0] && swprintf(buf, cap, L"%ls\\fluxent-gallery.ini", base) > 0;
}

int gallery_backdrop_load(void) {
	wchar_t path [MAX_PATH];
	FILE   *f = settings_path(path, MAX_PATH) ? _wfopen(path, L"rb") : NULL;
	int     v = 1;
	if (!f) return v;
	if (fscanf(f, "backdrop=%d", &v) != 1 || v < 0 || v > 3) v = 1;
	fclose(f);
	return v;
}

void gallery_backdrop_apply(FluxWindow *win, int backdrop) {
	if (win) flux_window_setbackdrop(win, backdrop);
	wchar_t path [MAX_PATH];
	FILE   *f = settings_path(path, MAX_PATH) ? _wfopen(path, L"wb") : NULL;
	if (!f) return;
	fprintf(f, "backdrop=%d\n", backdrop);
	fclose(f);
}

#ifdef _MSC_VER
  #define strdup _strdup
#endif

XtkNavItemDesc const kNavItems [PAGE_COUNT] = {
  [PAGE_HOME]              = {XTK_NAV_ITEM,      "Home",              "Home"                    },
  [PAGE_SEP_1]             = {XTK_NAV_SEPARATOR, NULL,                NULL                      },
  [PAGE_CAT_BASIC]         = {XTK_NAV_ITEM,      "CheckboxComposite", "Basic input"             },
  [PAGE_BUTTON]            = {XTK_NAV_CHILD,     NULL,                "Button"                  },
  [PAGE_SPLIT]             = {XTK_NAV_CHILD,     NULL,                "SplitButton"             },
  [PAGE_TOGGLE_SPLIT]      = {XTK_NAV_CHILD,     NULL,                "ToggleSplitButton"       },
  [PAGE_CHECKBOX]          = {XTK_NAV_CHILD,     NULL,                "CheckBox"                },
  [PAGE_COLOR_PICKER]      = {XTK_NAV_CHILD,     NULL,                "ColorPicker"             },
  [PAGE_COMBO]             = {XTK_NAV_CHILD,     NULL,                "ComboBox"                },
  [PAGE_RADIO]             = {XTK_NAV_CHILD,     NULL,                "RadioButton"             },
  [PAGE_RADIO_BUTTONS]     = {XTK_NAV_CHILD,     NULL,                "RadioButtons"            },
  [PAGE_RATING]            = {XTK_NAV_CHILD,     NULL,                "RatingControl"           },
  [PAGE_SLIDER]            = {XTK_NAV_CHILD,     NULL,                "Slider"                  },
  [PAGE_TOGGLE]            = {XTK_NAV_CHILD,     NULL,                "ToggleSwitch"            },
  [PAGE_CAT_COLLECTIONS]   = {XTK_NAV_ITEM,      "TiltDown",          "Collections"             },
  [PAGE_FLIPVIEW]          = {XTK_NAV_CHILD,     NULL,                "FlipView"                },
  [PAGE_GRIDVIEW]          = {XTK_NAV_CHILD,     NULL,                "GridView"                },
  [PAGE_ITEMS_VIEW]        = {XTK_NAV_CHILD,     NULL,                "ItemsView"               },
  [PAGE_LISTVIEW]          = {XTK_NAV_CHILD,     NULL,                "ListView"                },
  [PAGE_LISTBOX]           = {XTK_NAV_CHILD,     NULL,                "ListBox"                 },
  [PAGE_PULL_REFRESH]      = {XTK_NAV_CHILD,     NULL,                "PullToRefresh"           },
  [PAGE_DETAILS]           = {XTK_NAV_CHILD,     NULL,                "Details header"          },
  [PAGE_TREE_VIEW]         = {XTK_NAV_CHILD,     NULL,                "TreeView"                },
  [PAGE_CAT_DATETIME]      = {XTK_NAV_ITEM,      "DateTime",          "Date & time"             },
  [PAGE_CALENDAR]          = {XTK_NAV_CHILD,     NULL,                "CalendarView"            },
  [PAGE_DATE_PICKER]       = {XTK_NAV_CHILD,     NULL,                "DatePicker"              },
  [PAGE_TIME_PICKER]       = {XTK_NAV_CHILD,     NULL,                "TimePicker"              },
  [PAGE_LOOPING]           = {XTK_NAV_CHILD,     NULL,                "LoopingSelector"         },
  [PAGE_CAT_LAYOUT]        = {XTK_NAV_ITEM,      "PreviewLink",       "Layout & scrolling"      },
  [PAGE_EXPANDER]          = {XTK_NAV_CHILD,     NULL,                "Expander"                },
  [PAGE_SETTINGS_CONTROLS] = {XTK_NAV_CHILD,     NULL,                "SettingsCard & Expander" },
  [PAGE_SPLIT_VIEW]        = {XTK_NAV_CHILD,     NULL,                "SplitView"               },
  [PAGE_PAGER]             = {XTK_NAV_CHILD,     NULL,                "PagerControl"            },
  [PAGE_SCROLL_BAR]        = {XTK_NAV_CHILD,     NULL,                "ScrollBar"               },
  [PAGE_CAT_MEDIA]         = {XTK_NAV_ITEM,      "SlideShow",         "Media & motion"          },
  [PAGE_IMAGE]             = {XTK_NAV_CHILD,     NULL,                "Image"                   },
  [PAGE_PERSON_PICTURE]    = {XTK_NAV_CHILD,     NULL,                "PersonPicture"           },
  [PAGE_SHAPES]            = {XTK_NAV_CHILD,     NULL,                "Shapes & Canvas"         },
  [PAGE_MOTION]            = {XTK_NAV_CHILD,     NULL,                "Motion"                  },
  [PAGE_CAT_MENUS]         = {XTK_NAV_ITEM,      "Save",              "Menus, dialogs & flyouts"},
  [PAGE_COMMANDBAR]        = {XTK_NAV_CHILD,     NULL,                "CommandBar"              },
  [PAGE_MENUS]             = {XTK_NAV_CHILD,     NULL,                "Menus & links"           },
  [PAGE_DIALOG]            = {XTK_NAV_CHILD,     NULL,                "ContentDialog"           },
  [PAGE_TEACHING_TIP]      = {XTK_NAV_CHILD,     NULL,                "TeachingTip"             },
  [PAGE_CAT_NAVIGATION]    = {XTK_NAV_ITEM,      "GlobalNavButton",   "Navigation"              },
  [PAGE_BREADCRUMB]        = {XTK_NAV_CHILD,     NULL,                "BreadcrumbBar"           },
  [PAGE_NAVIGATION_VIEW]   = {XTK_NAV_CHILD,     NULL,                "NavigationView"          },
  [PAGE_SEGMENTED]         = {XTK_NAV_CHILD,     NULL,                "Segmented"               },
  [PAGE_SELECTOR_BAR]      = {XTK_NAV_CHILD,     NULL,                "SelectorBar"             },
  [PAGE_TABVIEW]           = {XTK_NAV_CHILD,     NULL,                "TabView"                 },
  [PAGE_CAT_STATUS]        = {XTK_NAV_ITEM,      "Info",              "Status & info"           },
  [PAGE_BADGE]             = {XTK_NAV_CHILD,     NULL,                "InfoBadge"               },
  [PAGE_INFOBAR]           = {XTK_NAV_CHILD,     NULL,                "InfoBar"                 },
  [PAGE_PROGRESS]          = {XTK_NAV_CHILD,     NULL,                "Progress"                },
  [PAGE_TOOLTIP]           = {XTK_NAV_CHILD,     NULL,                "ToolTip"                 },
  [PAGE_CAT_TEXT]          = {XTK_NAV_ITEM,      "Font",              "Text"                    },
  [PAGE_AUTOSUGGEST]       = {XTK_NAV_CHILD,     NULL,                "AutoSuggestBox"          },
  [PAGE_NUMBERBOX]         = {XTK_NAV_CHILD,     NULL,                "NumberBox"               },
  [PAGE_TYPOGRAPHY]        = {XTK_NAV_CHILD,     NULL,                "Typography"              },
  [PAGE_TEXTBOX]           = {XTK_NAV_CHILD,     NULL,                "TextBox"                 },
  [PAGE_CAT_WINDOWING]     = {XTK_NAV_ITEM,      "TaskView",          "Windowing & system"      },
  [PAGE_TITLE_BAR]         = {XTK_NAV_CHILD,     NULL,                "TitleBar"                },
  [PAGE_MATERIALS]         = {XTK_NAV_CHILD,     NULL,                "Materials"               },
  [PAGE_DRAG_DROP]         = {XTK_NAV_CHILD,     NULL,                "Drag and drop"           },
  [PAGE_SETTINGS]          = {XTK_NAV_FOOTER,    "Settings",          "Settings"                },
};

char const *const kCategoryBlurbs [PAGE_COUNT] = {
  [PAGE_CAT_BASIC] = "Buttons, checkboxes, color picker, combos, radios, ratings, sliders, and switches.",
  [PAGE_CAT_COLLECTIONS]
  = "FlipView, GridView, ItemsView, ListView, ListBox, PullToRefresh, details header, and TreeView.",
  [PAGE_CAT_DATETIME]   = "CalendarView, DatePicker, TimePicker, and the LoopingSelector beneath the pickers.",
  [PAGE_CAT_LAYOUT]     = "Expander, SettingsCard, SplitView, PagerControl, and ScrollBar.",
  [PAGE_CAT_MEDIA]      = "Images decoded through WIC, PersonPicture, vector shapes, Canvas, and motion.",
  [PAGE_CAT_MENUS]      = "CommandBar, menus and links, ContentDialog, and TeachingTip.",
  [PAGE_CAT_NAVIGATION] = "BreadcrumbBar, NavigationView, Segmented, SelectorBar, and TabView.",
  [PAGE_CAT_STATUS]     = "InfoBadge, InfoBar, progress, and tooltips.",
  [PAGE_CAT_TEXT]       = "AutoSuggestBox, NumberBox, typography, and TextBox.",
  [PAGE_CAT_WINDOWING]  = "TitleBar, window materials, and drag and drop.",
};

enum
{
	SEARCH_SUBSTRING = 1,
	SEARCH_PREFIX,
	SEARCH_EXACT,
};

static struct {
	int         page;
	char const *label;
} const search_aliases [] = {
  {PAGE_TEXTBOX,           "PasswordBox"     },
  {PAGE_PROGRESS,          "ProgressBar"     },
  {PAGE_PROGRESS,          "ProgressRing"    },
  {PAGE_FLIPVIEW,          "PipsPager"       },
  {PAGE_MENUS,             "HyperlinkButton" },
  {PAGE_MENUS,             "MenuBar"         },
  {PAGE_MENUS,             "MenuFlyout"      },
  {PAGE_PULL_REFRESH,      "RefreshContainer"},
  {PAGE_SETTINGS_CONTROLS, "SettingsExpander"},
};

static bool search_key(char out [128], char const *text) {
	if (!text) return false;
	size_t n = 0;
	for (; *text; text++) {
		unsigned char ch = ( unsigned char ) *text;
		if (!isalnum(ch)) continue;
		if (n == 127) return false;
		out [n++] = ( char ) tolower(ch);
	}
	out [n] = '\0';
	return n != 0;
}

static int search_match(char const *query, char const *label) {
	char key [128];
	if (!search_key(key, label)) return 0;
	char const *match = strstr(key, query);
	if (!match) return 0;
	if (match != key) return SEARCH_SUBSTRING;
	return strcmp(key, query) == 0 ? SEARCH_EXACT : SEARCH_PREFIX;
}

static int search_page_rank(char const *query, int page) {
	int best = search_match(query, kNavItems [page].label);
	for (size_t i = 0; i < sizeof(search_aliases) / sizeof(search_aliases [0]); i++) {
		if (search_aliases [i].page != page) continue;
		int rank = search_match(query, search_aliases [i].label);
		if (rank > best) best = rank;
	}
	return best;
}

static int search_append(char const *key, int rank, char const **out, int n) {
	for (int page = 0; page < PAGE_COUNT && n < CONTROL_SEARCH_LIMIT; page++) {
		char const *label = kNavItems [page].label;
		if (search_page_rank(key, page) == rank) out [n++] = label;
	}
	return n;
}

int gallery_search_items(char const *query, char const *out [CONTROL_SEARCH_LIMIT]) {
	char key [128];
	if (!search_key(key, query)) return 0;
	int n = 0;
	for (int rank = SEARCH_EXACT; rank >= SEARCH_SUBSTRING; rank--) n = search_append(key, rank, out, n);
	return n;
}

static int search_page(char const *query) {
	char key [128];
	if (!search_key(key, query)) return -1;
	int found = -1;
	for (int page = 0; page < PAGE_COUNT; page++) {
		int rank = search_page_rank(key, page);
		if (rank == SEARCH_EXACT) return page;
		if (rank) found = found == -1 ? page : -2;
	}
	return found;
}

void gallery_model_init(Model *m) {
	memset(m, 0, sizeof(*m));
	m->combo_sel       = -1;
	m->nav_demo_sel    = GALLERY_NAV_DEMO_HOME;
	m->backdrop        = 1;
	m->combo_font      = -1;
	m->combo_drop_font = -1;
	m->slider_basic    = 50.0f;
	m->scrollbar_v     = 200.0;
	m->scrollbar_h     = 0.0;
	m->looping_sel     = 3;
	m->date_pick       = 20261012;
	m->time_pick       = 14 * 60 + 30;
	m->time_pick_24    = 9 * 60;
	m->cal_date        = 20261014;
	m->color_pick      = 0x0078d4ffu;
	m->color_alpha     = 0xe81123c0u;
	m->slider_step     = 800.0f;
	m->slider_tick     = 40.0f;
	m->slider_rev      = 30.0f;
	m->quantity        = 1.0;
	m->bar_open [0] = m->bar_open [1] = m->bar_open [2] = m->bar_open [3] = true;
	m->tab_ids [0]                                                        = 1;
	m->tab_ids [1]                                                        = 2;
	m->tab_ids [2]                                                        = 3;
	m->ntab                                                               = 3;
	m->next_tab_id                                                        = 4;
	m->dialog_result                                                      = -1;
	m->list_sel                                                           = -1;
	m->multi_lead                                                         = -1;
	m->shape_stretch                                                      = XTK_STRETCH_UNIFORM;
	m->grid_sel                                                           = -1;
	m->listbox_sel                                                        = -1;
	m->asb_chosen                                                         = -1;
	m->badge_value                                                        = 5;
	m->progress                                                           = 60.0f;
	m->radio_buttons_sel                                                  = 0;
	m->rating_glyph                                                       = -1.0;
	m->rating_value                                                       = -1.0;
	m->selector_sel                                                       = 0;
	m->segmented_sel [GALLERY_SEG_LABELED]                                = -1;
	for (int i = 0; i < SETTINGS_SWITCHES; i++) m->settings_switch [i] = true;
	m->settings_expanded  = true;
	m->settings_combo     = 2;
	m->tree_sel           = 0;
	m->tree_invoke        = -1;
	m->tree_docs_expanded = true;
	m->items_sel          = -1;
	m->items_invoke       = -1;
	m->breadcrumb_deep    = -1;
	m->breadcrumb_click   = -1;
	m->tip_close_reason   = -1;
	m->check_state        = XTK_CHECK_INDETERMINATE;
	m->slider_vert        = 40.0f;
	for (int i = 0; i < DET_COLS; i++) m->det_order [i] = i;
	m->cb_last = -1;
	m->dd_done = -1;
	wchar_t exe [512];
	DWORD   n = GetModuleFileNameW(NULL, exe, 512);
	if (n && n < 512) WideCharToMultiByte(CP_UTF8, 0, exe, -1, m->dd_exe, sizeof(m->dd_exe), NULL, NULL);
	m->det_width [0]           = 340.0f;
	m->det_width [1]           = 280.0f;
	m->det_width [2]           = 240.0f;
	m->det_width [3]           = 200.0f;
	m->det_ctx_row             = -1;
	m->det_ctx_action          = -1;
	m->slider_range_lo         = 30.0f;
	m->slider_range_hi         = 70.0f;
	m->combo_edit_sel          = -1;
	m->prev_page               = PAGE_HOME;
	m->split_open              = true;
	m->split_open_len          = 256.0f;
	m->split_compact_len       = 48.0f;
	m->tb_sel_text             = strdup("Hello Xent TextBox");
	m->split_nav               = -1;
	m->motion_imp_mask         = XTK_MOTION_ALL;
	m->motion_theme_kind       = XTK_THEME_TRANSITION_ENTRANCE;
	m->motion_item_ids [0]     = 1;
	m->motion_item_ids [1]     = 2;
	m->motion_item_ids [2]     = 3;
	m->motion_item_count       = 3;
	m->motion_item_next        = 4;
	m->motion_frame_kind       = XTK_NAV_TRANSITION_SLIDE_RIGHT;
	m->motion_reduced_override = -1;
	m->nav_demo_sel            = GALLERY_NAV_DEMO_HOME;
	m->nav_demo_display        = XTK_NAV_DISPLAY_COMPACT;
	m->dialog_primary_en       = true;
	m->bar_custom_open         = true;
	m->bar_icon_vis            = true;
	m->time_has                = true;
	m->color_ring              = 0x3b82f6ffu;
	m->cb_stage                = "Closed";
	m->cb_ovf_action           = -1;
	m->cb_flyout_choice        = -1;
	xtk_framestack_init(&m->nav_frame, GALLERY_NAV_DEMO_HOME);
}

static int tab_selection_after_close(Model const *m, int index) {
	if (m->ntab == 1) return -1;
	if (m->tab_sel > index) return m->tab_sel - 1;
	if (m->tab_sel != index) return m->tab_sel;
	return index < m->ntab - 1 ? index : m->ntab - 2;
}

static void tab_close(Model *m, int index) {
	if (index < 0 || index >= m->ntab) return;
	int selection = tab_selection_after_close(m, index);
	memmove(&m->tab_ids [index], &m->tab_ids [index + 1], sizeof(int) * ( size_t ) (m->ntab - index - 1));
	m->ntab--;
	m->tab_sel = selection;
	m->tab_gen++;
}

static int tab_selection_after_move(int sel, int from, int to) {
	if (sel == from) return to;
	if (from < sel && sel <= to) return sel - 1;
	if (to <= sel && sel < from) return sel + 1;
	return sel;
}

static void tab_move(Model *m, int from, int to) {
	if (from < 0 || to < 0 || from >= m->ntab || to >= m->ntab || from == to) return;
	int id = m->tab_ids [from];
	if (from < to) memmove(&m->tab_ids [from], &m->tab_ids [from + 1], sizeof(int) * ( size_t ) (to - from));
	else memmove(&m->tab_ids [to + 1], &m->tab_ids [to], sizeof(int) * ( size_t ) (from - to));
	m->tab_ids [to] = id;
	m->tab_sel      = tab_selection_after_move(m->tab_sel, from, to);
	m->tab_gen++;
}

static void tab_add(Model *m) {
	if (m->ntab >= 8) return;
	m->tab_ids [m->ntab] = m->next_tab_id++;
	m->tab_sel           = m->ntab;
	m->ntab++;
	m->tab_gen++;
}

typedef void (*GalleryMsgFn)(Model *m, XtkMsg msg);

static void  go_page(Model *m, int page) {
	if (page == m->page) return;
	m->prev_page   = m->page;
	m->page        = page;
	m->tb_sel_push = 0;
}

static void msg_nav(Model *m, XtkMsg msg) { go_page(m, msg.i); }

static void msg_click(Model *m, XtkMsg msg) {
	( void ) msg;
	m->clicks++;
}

static void msg_click_press(Model *m, XtkMsg msg) {
	( void ) msg;
	m->clicks_press++;
}

static void msg_click_hover(Model *m, XtkMsg msg) {
	( void ) msg;
	m->clicks_hover++;
}

static void msg_button_disable(Model *m, XtkMsg msg) { m->button_disabled = msg.b; }

static void msg_check_a(Model *m, XtkMsg msg) { m->check_a = msg.b; }

static void msg_check_b(Model *m, XtkMsg msg) { m->check_b = msg.b; }

static void msg_radio(Model *m, XtkMsg msg) {
	if (msg.b) m->radio = msg.tag - MSG_RADIO_0;
}

static void msg_combo(Model *m, XtkMsg msg) { m->combo_sel = msg.i; }

static void msg_combo_font(Model *m, XtkMsg msg) { m->combo_font = msg.i; }

static void msg_combo_drop_font(Model *m, XtkMsg msg) { m->combo_drop_font = msg.i; }

static void msg_slider_basic(Model *m, XtkMsg msg) { m->slider_basic = msg.f; }

static void msg_slider_step(Model *m, XtkMsg msg) { m->slider_step = msg.f; }

static void msg_slider_tick(Model *m, XtkMsg msg) { m->slider_tick = msg.f; }

static void msg_scrollbar_v(Model *m, XtkMsg msg) { m->scrollbar_v = msg.d; }

static void msg_scrollbar_h(Model *m, XtkMsg msg) { m->scrollbar_h = msg.d; }

static void msg_looping(Model *m, XtkMsg msg) { m->looping_sel = msg.i; }

static void msg_date_picker(Model *m, XtkMsg msg) { m->date_pick = msg.i; }

static void msg_time_picker(Model *m, XtkMsg msg) {
	m->time_has  = msg.i >= 0;
	m->time_pick = msg.i >= 0 ? msg.i : 0;
}

static void msg_time_picker_24(Model *m, XtkMsg msg) { m->time_pick_24 = msg.i; }

static void msg_calendar(Model *m, XtkMsg msg) {
	if (msg.b) m->cal_date = msg.i;
	else if (m->cal_date == msg.i) m->cal_date = 0;
}

static void msg_calendar_multi(Model *m, XtkMsg msg) {
	int at = -1;
	for (int i = 0; i < m->cal_multi_count; i++)
		if (m->cal_multi [i] == msg.i) at = i;
	if (msg.b && at < 0 && m->cal_multi_count < 16) m->cal_multi [m->cal_multi_count++] = msg.i;
	if (!msg.b && at >= 0) m->cal_multi [at] = m->cal_multi [--m->cal_multi_count];
}

static void msg_color_picker(Model *m, XtkMsg msg) { m->color_pick = ( unsigned ) msg.i; }

static void msg_color_alpha(Model *m, XtkMsg msg) { m->color_alpha = ( unsigned ) msg.i; }

static void msg_light(Model *m, XtkMsg msg) { m->light_on = msg.b; }

static void msg_toggle_work(Model *m, XtkMsg msg) { m->work_on = msg.b; }

static void msg_name(Model *m, XtkMsg msg) {
	free(m->name);
	m->name = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
}

static int count_lines(char const *text) {
	if (!text || !text [0]) return 0;
	int lines = 1;
	for (char const *p = text; *p; p++)
		if (*p == '\n') lines++;
	return lines;
}

static void msg_password(Model *m, XtkMsg msg) {
	free(m->password);
	m->password   = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
	m->pass_chars = m->password ? ( int ) strlen(m->password) : 0;
}

static void msg_notes(Model *m, XtkMsg msg) {
	free(m->notes);
	m->notes      = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
	m->note_chars = m->notes ? ( int ) strlen(m->notes) : 0;
	m->note_lines = count_lines(m->notes);
}

static void msg_quantity(Model *m, XtkMsg msg) { m->quantity = msg.d; }

static void msg_bar_close(Model *m, XtkMsg msg) {
	if (msg.i >= 0 && msg.i < BAR_COUNT) m->bar_open [msg.i] = false;
}

static void msg_bars_reset(Model *m, XtkMsg msg) {
	( void ) msg;
	for (int i = 0; i < BAR_COUNT; i++) m->bar_open [i] = true;
}

static void msg_badge_delta(Model *m, XtkMsg msg) {
	m->badge_value += msg.i;
	if (m->badge_value < 0) m->badge_value = 0;
}

static void msg_progress(Model *m, XtkMsg msg) { m->progress = msg.f; }

static void msg_indeterminate(Model *m, XtkMsg msg) { m->indeterminate = msg.b; }

static void msg_menu(Model *m, XtkMsg msg) { m->menu_choice = msg.i; }

static void msg_dropdown(Model *m, XtkMsg msg) { m->drop_choice = msg.i; }

static void msg_repeat(Model *m, XtkMsg msg) {
	( void ) msg;
	m->repeats++;
}

static void msg_expand(Model *m, XtkMsg msg) { m->expanded = msg.b; }

static void msg_split_primary(Model *m, XtkMsg msg) {
	( void ) msg;
	m->split_action = 1;
}

static void msg_split_menu(Model *m, XtkMsg msg) { m->split_action = msg.i + 2; }

static void msg_tab_select(Model *m, XtkMsg msg) { m->tab_sel = msg.i; }

static void msg_tab_close(Model *m, XtkMsg msg) { tab_close(m, msg.i); }

static void msg_tab_move(Model *m, XtkMsg msg) { tab_move(m, msg.i, ( int ) msg.d); }

static void msg_tab_add(Model *m, XtkMsg msg) {
	( void ) msg;
	tab_add(m);
}

static void msg_dialog_open(Model *m, XtkMsg msg) {
	( void ) msg;
	m->dialog_open = true;
}

static void msg_dialog_result(Model *m, XtkMsg msg) {
	m->dialog_open   = false;
	m->dialog_result = msg.i;
}

static void msg_list_select(Model *m, XtkMsg msg) { m->list_sel = msg.i; }

static void msg_multi_select(Model *m, XtkMsg msg) { m->multi_lead = msg.i; }

static void msg_multi_ranges(Model *m, XtkMsg msg) {
	XtkSelRange const *src = ( XtkSelRange const * ) msg.ptr;
	int                n   = src && msg.i > 0 ? msg.i : 0;
	if (n > 16) n = 16;
	m->multi_nrange = n;
	if (n > 0) memcpy(m->multi_ranges, src, ( size_t ) n * sizeof(*src));
	m->multi_count = src && msg.i > 0 ? ( int ) xtk_selranges_count(src, ( uint32_t ) msg.i) : 0;
	m->multi_lead  = ( int ) msg.d;
}

static void msg_multi_preset(Model *m, XtkMsg msg) {
	if (msg.i == 0) {
		m->multi_nrange = 0;
		m->multi_count  = 0;
		m->multi_lead   = -1;
		return;
	}
	static XtkSelRange const kPreset [] = {
	  {1, 3},
      {6, 7}
    };
	m->multi_nrange = 2;
	memcpy(m->multi_ranges, kPreset, sizeof(kPreset));
	m->multi_count = ( int ) xtk_selranges_count(kPreset, 2);
	m->multi_lead  = 6;
}

static void msg_shape_stretch(Model *m, XtkMsg msg) {
	if (msg.i >= XTK_STRETCH_NONE && msg.i <= XTK_STRETCH_UNIFORM_TO_FILL) m->shape_stretch = msg.i;
}

static void       msg_grid_select(Model *m, XtkMsg msg) { m->grid_sel = msg.i; }

char const *const kCbCommands [CB_COUNT]
  = {"Add", "Edit", "Share", "Save", "Delete", "Copy", "Cut", "Paste", "Settings", "Print"};
char const *const        kDetHeaders [DET_COLS]         = {"Name", "Date modified", "Type", "Size"};

static char const *const kDetCells [DET_ROWS][DET_COLS] = {
  {"Assets",           "2026/10/02 14:21", "File folder",        ""        },
  {"Builds",           "2026/11/12 09:03", "File folder",        ""        },
  {"design-notes.md",  "2026/11/14 22:47", "Markdown Source",    "18 KB"   },
  {"gallery.png",      "2026/09/30 11:15", "PNG File",           "412 KB"  },
  {"installer.exe",    "2026/11/15 08:30", "Application",        "818 KB"  },
  {"LICENSE",          "2026/08/14 10:00", "File",               "1 KB"    },
  {"notes.txt",        "2026/07/21 16:42", "Text Document",      "3 KB"    },
  {"palette.json",     "2026/10/18 13:05", "JSON Source File",   "6 KB"    },
  {"release.zip",      "2026/11/14 23:59", "Compressed Folder",  "1,154 KB"},
  {"roadmap.docx",     "2026/06/02 09:12", "Microsoft Word Doc", "54 KB"   },
  {"screenshot-2.png", "2026/11/01 20:40", "PNG File",           "980 KB"  },
  {"theme.xaml",       "2026/05/11 18:27", "XAML File",          "22 KB"   },
};

static long const kDetSizes [DET_ROWS] = {-1, -1, 18, 412, 818, 1, 3, 6, 1154, 54, 980, 22};

char const       *gallery_det_cell(int row, int col) { return kDetCells [row][col]; }

static int        det_compare(int col, int a, int b) {
	if (col == 3) return (kDetSizes [a] > kDetSizes [b]) - (kDetSizes [a] < kDetSizes [b]);
	return strcmp(kDetCells [a][col], kDetCells [b][col]);
}

static bool det_in_order(Model const *m, int a, int b) {
	int c = det_compare(m->det_sort, a, b);
	return m->det_desc ? c >= 0 : c <= 0;
}

void gallery_det_rows(Model const *m, int out [DET_ROWS]) {
	for (int i = 0; i < DET_ROWS; i++) out [i] = i;
	for (int i = 1; i < DET_ROWS; i++) {
		int v = out [i], j = i;
		for (; j > 0 && !det_in_order(m, out [j - 1], v); j--) out [j] = out [j - 1];
		out [j] = v;
	}
}

float gallery_det_fit(int col) {
	size_t longest = strlen(kDetHeaders [col]);
	for (int r = 0; r < DET_ROWS; r++) {
		size_t n = strlen(kDetCells [r][col]);
		if (n > longest) longest = n;
	}
	return ( float ) longest * 7.0f + 36.0f + 12.0f;
}

static void msg_det_sort(Model *m, XtkMsg msg) {
	m->det_desc = m->det_sort == msg.i ? !m->det_desc : false;
	m->det_sort = msg.i;
}

static void msg_det_resize(Model *m, XtkMsg msg) { m->det_width [msg.i] = msg.f; }

static void msg_det_fit(Model *m, XtkMsg msg) { m->det_width [msg.i] = gallery_det_fit(msg.i); }

static void msg_det_reorder(Model *m, XtkMsg msg) {
	int col = ( int ) msg.d, from = 0;
	while (from < DET_COLS && m->det_order [from] != col) from++;
	if (from == DET_COLS || msg.i < 0) return;
	int vis = 0, to = -1;
	for (int i = 0; i < DET_COLS; i++) {
		if (m->det_hidden [m->det_order [i]]) continue;
		if (vis == msg.i) {
			to = i;
			break;
		}
		vis++;
	}
	if (to < 0 || to == from) return;
	int step = to > from ? 1 : -1;
	for (int i = from; i != to; i += step) m->det_order [i] = m->det_order [i + step];
	m->det_order [to] = col;
}

static void msg_det_toggle_col(Model *m, XtkMsg msg) {
	if (msg.i >= 1 && msg.i < DET_COLS) m->det_hidden [msg.i] = !m->det_hidden [msg.i];
}

static void msg_det_fit_all(Model *m, XtkMsg msg) {
	( void ) msg;
	for (int i = 0; i < DET_COLS; i++)
		if (!m->det_hidden [i]) m->det_width [i] = gallery_det_fit(i);
}

static void msg_det_scroll(Model *m, XtkMsg msg) {
	XtkScrollPos p  = xtk_msg_scrollpos(msg);
	m->det_scroll_x = p.x;
}

static void msg_det_ctx(Model *m, XtkMsg msg) {
	m->det_ctx_action = msg.i / 100;
	m->det_ctx_row    = msg.i % 100;
}

float gallery_det_total_w(Model const *m) {
	float w = 0.0f;
	for (int i = 0; i < DET_COLS; i++)
		if (!m->det_hidden [i]) w += m->det_width [i];
	return w;
}

static void msg_cb_action(Model *m, XtkMsg msg) {
	if (msg.i >= 0 && msg.i < CB_COUNT) m->cb_last = msg.i;
}

static void msg_cb_open(Model *m, XtkMsg msg) { m->cb_open = msg.b; }

static void msg_cb_fav(Model *m, XtkMsg msg) { m->cb_fav = msg.b; }

static void msg_cb_bold(Model *m, XtkMsg msg) { m->cb_bold = msg.b; }

static void msg_cb_opening(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cb_stage = "Opening";
	m->cb_evts++;
}

static void msg_cb_opened(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cb_open  = true;
	m->cb_stage = "Opened";
	m->cb_evts++;
}

static void msg_cb_closing(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cb_stage = "Closing";
	m->cb_evts++;
}

static void msg_cb_closed(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cb_open  = false;
	m->cb_stage = "Closed";
	m->cb_evts++;
}

static void msg_cb_overflow(Model *m, XtkMsg msg) {
	m->cb_ovf_action = msg.i;
	m->cb_ovf_count++;
}

static void msg_cb_flyout_item(Model *m, XtkMsg msg) { m->cb_flyout_choice = msg.i; }

static void msg_cb_filter(Model *m, XtkMsg msg) {
	free(m->cb_filter);
	m->cb_filter = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
}

static void msg_listbox_select(Model *m, XtkMsg msg) { m->listbox_sel = msg.i; }

static void msg_flip_select(Model *m, XtkMsg msg) { m->flip_page = msg.i; }

static void msg_asb_text(Model *m, XtkMsg msg) {
	free(m->asb_text);
	m->asb_text   = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
	m->asb_chosen = -1;
}

static void msg_asb_query(Model *m, XtkMsg msg) {
	free(m->asb_query);
	m->asb_query = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
}

static void msg_asb_chosen(Model *m, XtkMsg msg) { m->asb_chosen = msg.i; }

static void msg_radio_buttons(Model *m, XtkMsg msg) { m->radio_buttons_sel = msg.i; }

static void msg_rating(Model *m, XtkMsg msg) { m->rating_value = msg.d; }

static void msg_rating_glyph(Model *m, XtkMsg msg) { m->rating_glyph = msg.d; }

static void msg_toggle_split(Model *m, XtkMsg msg) { m->toggle_split_checked = msg.b; }

static void msg_toggle_split_click(Model *m, XtkMsg msg) {
	( void ) msg;
	m->toggle_split_menu = 0;
}

static void msg_toggle_split_menu(Model *m, XtkMsg msg) { m->toggle_split_menu = msg.i + 1; }

static void msg_breadcrumb(Model *m, XtkMsg msg) { m->breadcrumb_click = msg.i; }

static void msg_breadcrumb_deep(Model *m, XtkMsg msg) { m->breadcrumb_deep = msg.i; }

static void msg_selector_bar(Model *m, XtkMsg msg) { m->selector_sel = msg.i; }

static void msg_segmented_labeled(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_LABELED] = msg.i; }

static void msg_segmented_icons(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_ICONS] = msg.i; }

static void msg_segmented_plain(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_PLAIN] = msg.i; }

static void msg_segmented_vertical(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_VERTICAL] = msg.i; }

static void msg_segmented_pivot(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_PIVOT] = msg.i; }

static void msg_segmented_button(Model *m, XtkMsg msg) { m->segmented_sel [GALLERY_SEG_BUTTON] = msg.i; }

static void msg_segmented_ranges(Model *m, XtkMsg msg) {
	int limit           = ( int ) (sizeof(m->segmented_ranges) / sizeof(m->segmented_ranges [0]));
	m->segmented_nrange = msg.ptr && msg.i > 0 ? (msg.i < limit ? msg.i : limit) : 0;
	if (m->segmented_nrange > 0)
		memcpy(m->segmented_ranges, msg.ptr, ( size_t ) m->segmented_nrange * sizeof(m->segmented_ranges [0]));
}

static void msg_settings_switch(Model *m, XtkMsg msg) {
	if (msg.i >= 0 && msg.i < SETTINGS_SWITCHES) m->settings_switch [msg.i] = msg.b;
}

static void msg_settings_combo(Model *m, XtkMsg msg) { m->settings_combo = msg.i; }

static void msg_settings_click(Model *m, XtkMsg msg) {
	if (msg.i >= 0 && msg.i < SETTINGS_CLICKS) m->settings_clicks [msg.i]++;
}

static void msg_settings_expand(Model *m, XtkMsg msg) { m->settings_expanded = msg.b; }

static void msg_settings_check(Model *m, XtkMsg msg) { m->settings_check = msg.b; }

static void msg_settings_reset(Model *m, XtkMsg msg) {
	( void ) msg;
	m->settings_clicks [2] = 0;
	m->settings_clicks [3] = 0;
	m->settings_check      = false;
}

static void msg_tip_open(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tip_open = !m->tip_open;
}

static void msg_tip_close(Model *m, XtkMsg msg) {
	m->tip_open         = false;
	m->tip_close_reason = msg.i;
}

static void msg_tip_action(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tip_actions++;
}

static void msg_tree_select(Model *m, XtkMsg msg) { m->tree_sel = msg.i > 0 ? msg.i : 0; }

static void msg_tree_expand(Model *m, XtkMsg msg) {
	if (msg.i == 0) {
		m->tree_docs_expanded = msg.b;
		return;
	}
	int pictures = m->tree_docs_expanded ? 3 : 1;
	if (msg.i == pictures) m->tree_pictures_expanded = msg.b;
}

static void msg_tree_invoke(Model *m, XtkMsg msg) { m->tree_invoke = msg.i; }

static void msg_items_select(Model *m, XtkMsg msg) { m->items_sel = msg.i; }

static void msg_items_invoke(Model *m, XtkMsg msg) { m->items_invoke = msg.i; }

static void msg_refresh(Model *m, XtkMsg msg) {
	( void ) msg;
	m->refresh_busy = true;
	m->refresh_count++;
}

static void msg_refresh_done(Model *m, XtkMsg msg) {
	( void ) msg;
	m->refresh_busy = false;
}

static void msg_pp_badge(Model *m, XtkMsg msg) {
	m->pp_badge += msg.i;
	if (m->pp_badge < 0) m->pp_badge = 0;
}

static void msg_pp_group(Model *m, XtkMsg msg) { m->pp_group = msg.b; }

static void msg_pager_select(Model *m, XtkMsg msg) { m->pager_page = msg.i; }

static void msg_pager_number(Model *m, XtkMsg msg) { m->pager_number = msg.i; }

static void msg_pager_combo(Model *m, XtkMsg msg) { m->pager_combo = msg.i; }

static void msg_split_toggle(Model *m, XtkMsg msg) {
	( void ) msg;
	m->split_open = !m->split_open;
}

static void msg_split_mode(Model *m, XtkMsg msg) { m->split_mode = msg.i; }

static void msg_split_open(Model *m, XtkMsg msg) { m->split_open = msg.b; }

static void msg_split_place(Model *m, XtkMsg msg) { m->split_right = msg.b; }

static void msg_split_openlen(Model *m, XtkMsg msg) { m->split_open_len = msg.f; }

static void msg_split_compactlen(Model *m, XtkMsg msg) { m->split_compact_len = msg.f; }

static void msg_split_nav(Model *m, XtkMsg msg) { m->split_nav = msg.i; }

static void msg_tb_back(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tb_back_clicks++;
}

static void msg_tb_pane(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tb_pane_clicks++;
}

static void msg_tb_slots(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tb_slots = !m->tb_slots;
}

static void msg_check_tri(Model *m, XtkMsg msg) { m->check_state = msg.i; }

static void msg_slider_vert(Model *m, XtkMsg msg) { m->slider_vert = msg.f; }

static void msg_slider_range(Model *m, XtkMsg msg) {
	m->slider_range_lo = msg.f;
	m->slider_range_hi = ( float ) msg.d;
}

static void msg_combo_edit(Model *m, XtkMsg msg) { m->combo_edit_sel = msg.i; }

static void msg_combo_submit(Model *m, XtkMsg msg) {
	free(m->combo_submit);
	m->combo_submit = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
}

static void msg_dd_hover(Model *m, XtkMsg msg) { m->dd_hover = msg.b; }

static void msg_dd_drop(Model *m, XtkMsg msg) {
	free(m->dd_drop);
	m->dd_drop  = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
	m->dd_files = msg.tag == MSG_DD_FILES;
}

static void msg_dd_done(Model *m, XtkMsg msg) { m->dd_done = msg.i; }

static void msg_backdrop(Model *m, XtkMsg msg) {
	if (msg.i < 0 || msg.i > 3) return;
	m->backdrop = msg.i;
}

static void msg_rtl(Model *m, XtkMsg msg) { m->rtl = msg.b; }

static void msg_nav_style(Model *m, XtkMsg msg) { m->nav_style = msg.i > 0 || msg.b; }

static int  nav_demo_page(Model const *m, int index) {
	return !m->nav_demo_lazy_loaded && index >= GALLERY_NAV_DEMO_CHILDREN ? index + GALLERY_NAV_DEMO_CHILD_COUNT
	                                                                      : index;
}

static int nav_demo_index(Model const *m, int page) {
	return !m->nav_demo_lazy_loaded && page >= GALLERY_NAV_DEMO_CHILDREN ? page - GALLERY_NAV_DEMO_CHILD_COUNT : page;
}

static void nav_demo_push(Model *m, int next) {
	if (next == m->nav_demo_sel) return;
	XtkNavTransitionKind tr = xtk_nav_transition(m->nav_demo_sel, next, kNavDemoPaneModes [m->nav_demo_mode]);
	xtk_framestack_navigate(&m->nav_frame, nav_demo_page(m, next), tr);
	m->nav_demo_sel = next;
}

static void msg_nav_demo(Model *m, XtkMsg msg) { nav_demo_push(m, msg.i); }

static void msg_nav_demo_hide(Model *m, XtkMsg msg) { m->nav_demo_hide = msg.b || msg.i > 0; }

static void msg_nav_demo_mode(Model *m, XtkMsg msg) {
	if (( unsigned ) msg.i < GALLERY_NAV_DEMO_MODES) m->nav_demo_mode = msg.i;
}

static void msg_nav_demo_hide_header(Model *m, XtkMsg msg) { m->nav_demo_hide_header = msg.b || msg.i > 0; }

static void msg_nav_demo_pick(Model *m, XtkMsg msg) {
	( void ) msg;
	nav_demo_push(m, XTK_NAV_SETTINGS);
}

static void msg_nav_demo_back(Model *m, XtkMsg msg) {
	( void ) msg;
	if (xtk_framestack_goback(&m->nav_frame))
		m->nav_demo_sel = nav_demo_index(m, xtk_framestack_desc(&m->nav_frame).page_key);
}

static void msg_nav_demo_fwd(Model *m, XtkMsg msg) {
	( void ) msg;
	if (xtk_framestack_goforward(&m->nav_frame))
		m->nav_demo_sel = nav_demo_index(m, xtk_framestack_desc(&m->nav_frame).page_key);
}

static void msg_nav_demo_hide_toggle(Model *m, XtkMsg msg) { m->nav_demo_hide_toggle = msg.b || msg.i > 0; }

static void msg_nav_demo_narrow_pane(Model *m, XtkMsg msg) { m->nav_demo_narrow_pane = msg.b || msg.i > 0; }

static void msg_nav_demo_follow_focus(Model *m, XtkMsg msg) { m->nav_demo_follow_focus = msg.b || msg.i > 0; }

static void msg_nav_demo_expand(Model *m, XtkMsg msg) {
	if (msg.i != 2) return;
	m->nav_demo_lazy_expanded = msg.b;
	if (msg.b && !m->nav_demo_lazy_loaded) {
		m->nav_demo_sel         = nav_demo_page(m, m->nav_demo_sel);
		m->nav_demo_lazy_loaded = true;
	}
}

static void msg_nav_demo_pane_evt(Model *m, XtkMsg msg) {
	( void ) msg;
	m->nav_demo_pane_evts++;
}

static void msg_nav_demo_display(Model *m, XtkMsg msg) { m->nav_demo_display = msg.i; }

static void msg_menu_wrap(Model *m, XtkMsg msg) { m->menu_wrap = msg.b; }

static void msg_menu_zoom(Model *m, XtkMsg msg) {
	if (msg.b || msg.i >= 0) m->menu_zoom = msg.i;
}

static void msg_flyout_opened(Model *m, XtkMsg msg) {
	( void ) msg;
	m->flyout_open = true;
	m->flyout_evts++;
}

static void msg_flyout_close(Model *m, XtkMsg msg) {
	( void ) msg;
	m->flyout_open = false;
}

static void msg_flyout_evt(Model *m, XtkMsg msg) {
	( void ) msg;
	m->flyout_evts++;
}

static void msg_tooltip_evt(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tooltip_evts++;
}

static void msg_dialog_primary_en(Model *m, XtkMsg msg) { m->dialog_primary_en = msg.b; }

static void msg_dialog_full(Model *m, XtkMsg msg) { m->dialog_full = msg.b; }

static void msg_dialog_lock(Model *m, XtkMsg msg) { m->dialog_lock = msg.b; }

static void msg_dialog_closing(Model *m, XtkMsg msg) {
	( void ) msg;
	m->dialog_closings++;
}

static void msg_tip_hero_place(Model *m, XtkMsg msg) {
	m->tip_hero_place = (m->tip_hero_place + 1) % 3;
	( void ) msg;
}

static void msg_tip_unconstrain(Model *m, XtkMsg msg) { m->tip_unconstrain = msg.b; }

static void msg_bar_custom_toggle(Model *m, XtkMsg msg) {
	( void ) msg;
	m->bar_custom_open = !m->bar_custom_open;
}

static void msg_bar_icon_vis(Model *m, XtkMsg msg) { m->bar_icon_vis = msg.b; }

static void msg_bar_action(Model *m, XtkMsg msg) {
	( void ) msg;
	m->bar_actions++;
}

static void msg_expand_up(Model *m, XtkMsg msg) { m->expanded_up = msg.b; }

static void msg_expand_check(Model *m, XtkMsg msg) { m->expand_check = msg.b; }

static void msg_expand_expanding(Model *m, XtkMsg msg) {
	( void ) msg;
	m->expand_expanding++;
}

static void msg_expand_collapsed(Model *m, XtkMsg msg) {
	( void ) msg;
	m->expand_collapsed++;
}

static void msg_split_scrim(Model *m, XtkMsg msg) { m->split_scrim = msg.b; }

static void msg_split_evt(Model *m, XtkMsg msg) {
	( void ) msg;
	m->split_evts++;
}

static void msg_control_search_text(Model *m, XtkMsg msg) {
	snprintf(m->control_query, sizeof(m->control_query), "%s", msg.ptr ? ( char const * ) msg.ptr : "");
}

static void msg_control_search_query(Model *m, XtkMsg msg) {
	int page = search_page(msg.ptr);
	if (page < 0) return;
	go_page(m, page);
	m->control_query [0] = '\0';
}

static void msg_motion_imp_state(Model *m, XtkMsg msg) { m->motion_imp_step = msg.i; }

static void msg_motion_imp_mask(Model *m, XtkMsg msg) { m->motion_imp_mask ^= ( uint32_t ) msg.i; }

static void msg_motion_enter_kind(Model *m, XtkMsg msg) { m->motion_theme_kind = msg.i; }

static void msg_motion_item_add(Model *m, XtkMsg msg) {
	( void ) msg;
	if (m->motion_item_count < 8) m->motion_item_ids [m->motion_item_count++] = m->motion_item_next++;
}

static void msg_motion_item_remove(Model *m, XtkMsg msg) {
	( void ) msg;
	if (m->motion_item_count > 0) m->motion_item_count--;
}

static void msg_motion_item_shuffle(Model *m, XtkMsg msg) {
	( void ) msg;
	if (m->motion_item_count < 2) return;
	int first = m->motion_item_ids [0];
	for (int i = 0; i < m->motion_item_count - 1; i++) m->motion_item_ids [i] = m->motion_item_ids [i + 1];
	m->motion_item_ids [m->motion_item_count - 1] = first;
}

static void msg_motion_frame_kind(Model *m, XtkMsg msg) { m->motion_frame_kind = msg.i; }

static void msg_motion_frame_step(Model *m, XtkMsg msg) {
	m->motion_frame_back = msg.i < 0;
	m->motion_frame_page = (m->motion_frame_page + (msg.i < 0 ? 3 : 1)) % 4;
}

static void msg_motion_conn_kind(Model *m, XtkMsg msg) { m->motion_conn_kind = msg.i; }

static void msg_motion_conn_toggle(Model *m, XtkMsg msg) {
	( void ) msg;
	m->motion_conn_detail = !m->motion_conn_detail;
}

static void msg_motion_reduced(Model *m, XtkMsg msg) { m->motion_reduced_override = msg.i; }

static void msg_tb_sel_text(Model *m, XtkMsg msg) {
	free(m->tb_sel_text);
	m->tb_sel_text = msg.ptr ? strdup(( char const * ) msg.ptr) : NULL;
}

static void msg_tb_sel_change(Model *m, XtkMsg msg) {
	m->tb_sel_start = xtk_msg_selstart(msg);
	m->tb_sel_len   = xtk_msg_sellength(msg);
}

static void msg_tb_sel_five(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tb_sel_start = 0;
	m->tb_sel_len   = 5;
	m->tb_sel_push++;
}

static void msg_tb_paste(Model *m, XtkMsg msg) {
	( void ) msg;
	m->tb_paste_count++;
}

static void msg_combo_open(Model *m, XtkMsg msg) { m->combo_open = msg.b || msg.i > 0; }

static void msg_combo_open_toggle(Model *m, XtkMsg msg) {
	( void ) msg;
	m->combo_open = !m->combo_open;
	m->combo_open_push++;
}

static void msg_asb_open(Model *m, XtkMsg msg) { m->asb_open = msg.b || msg.i > 0; }

static void msg_radio_ga(Model *m, XtkMsg msg) {
	if (msg.b) m->radio_ga = msg.tag - MSG_RADIO_A0;
}

static void msg_radio_gb(Model *m, XtkMsg msg) {
	if (msg.b) m->radio_gb = msg.tag - MSG_RADIO_B0;
}

static void msg_slider_rev(Model *m, XtkMsg msg) { m->slider_rev = msg.f; }

static void msg_slider_drag_start(Model *m, XtkMsg msg) {
	( void ) msg;
	m->slider_dragging = true;
}

static void msg_slider_drag_end(Model *m, XtkMsg msg) {
	( void ) msg;
	m->slider_dragging = false;
	m->slider_drags++;
}

static void msg_scroll_done(Model *m, XtkMsg msg) {
	( void ) msg;
	m->scroll_done++;
}

static void msg_tree_lazy_expand(Model *m, XtkMsg msg) {
	if (msg.i == 0) {
		if (msg.b) m->tree_lazy_loaded = true;
		m->tree_lazy_expanded = msg.b;
	}
}

static void msg_pips_wrap(Model *m, XtkMsg msg) { m->pips_wrap_sel = msg.i; }

static void msg_pips_endless(Model *m, XtkMsg msg) { m->pips_endless_sel = msg.i; }

static void msg_date_clear(Model *m, XtkMsg msg) {
	( void ) msg;
	m->date_pick = 0;
}

static void msg_time_clear(Model *m, XtkMsg msg) {
	( void ) msg;
	m->time_has = false;
}

static void msg_cal_preset(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cal_multi [0]   = 20260410;
	m->cal_multi [1]   = 20260415;
	m->cal_multi [2]   = 20260422;
	m->cal_multi_count = 3;
}

static void msg_cal_clear(Model *m, XtkMsg msg) {
	( void ) msg;
	m->cal_multi_count = 0;
}

static void msg_cal_load(Model *m, XtkMsg msg) {
	m->cal_load_first = msg.i;
	m->cal_load_last  = ( int ) msg.d;
	m->cal_load_count = 0;
	for (int month = m->cal_load_first / 100; month <= m->cal_load_last / 100; month += month % 100 == 12 ? 89 : 1)
		for (int day = 5; day <= 25; day += 10)
			if (m->cal_load_count < 128) m->cal_load_off [m->cal_load_count++] = month * 100 + day;
}

static void msg_cal_display(Model *m, XtkMsg msg) {
	if (msg.i >= 0 && msg.i <= 2) m->cal_display = msg.i;
}

static void               msg_color_ring(Model *m, XtkMsg msg) { m->color_ring = ( unsigned ) msg.i; }

static void               msg_color_ring_shape(Model *m, XtkMsg msg) { m->color_box_shape = msg.b; }

static void               msg_color_hide_spec(Model *m, XtkMsg msg) { m->color_hide_spec = msg.b; }

static GalleryMsgFn const k_msg_fn [] = {
  [MSG_NAV]                   = msg_nav,
  [MSG_CLICK]                 = msg_click,
  [MSG_BUTTON_DISABLE]        = msg_button_disable,
  [MSG_CHECK_A]               = msg_check_a,
  [MSG_CHECK_B]               = msg_check_b,
  [MSG_RADIO_0]               = msg_radio,
  [MSG_RADIO_1]               = msg_radio,
  [MSG_RADIO_2]               = msg_radio,
  [MSG_COMBO]                 = msg_combo,
  [MSG_COMBO_FONT]            = msg_combo_font,
  [MSG_SLIDER_BASIC]          = msg_slider_basic,
  [MSG_SLIDER_STEP]           = msg_slider_step,
  [MSG_SLIDER_TICK]           = msg_slider_tick,
  [MSG_SCROLLBAR_V]           = msg_scrollbar_v,
  [MSG_SCROLLBAR_H]           = msg_scrollbar_h,
  [MSG_LOOPING]               = msg_looping,
  [MSG_DATE_PICKER]           = msg_date_picker,
  [MSG_TIME_PICKER]           = msg_time_picker,
  [MSG_TIME_PICKER_24]        = msg_time_picker_24,
  [MSG_CALENDAR]              = msg_calendar,
  [MSG_CALENDAR_MULTI]        = msg_calendar_multi,
  [MSG_COLOR_PICKER]          = msg_color_picker,
  [MSG_COLOR_ALPHA]           = msg_color_alpha,
  [MSG_LIGHT]                 = msg_light,
  [MSG_NAME]                  = msg_name,
  [MSG_PASSWORD]              = msg_password,
  [MSG_NOTES]                 = msg_notes,
  [MSG_QUANTITY]              = msg_quantity,
  [MSG_BAR_CLOSE]             = msg_bar_close,
  [MSG_BARS_RESET]            = msg_bars_reset,
  [MSG_BADGE_DELTA]           = msg_badge_delta,
  [MSG_PROGRESS]              = msg_progress,
  [MSG_INDETERMINATE]         = msg_indeterminate,
  [MSG_MENU]                  = msg_menu,
  [MSG_DROPDOWN]              = msg_dropdown,
  [MSG_REPEAT]                = msg_repeat,
  [MSG_EXPAND]                = msg_expand,
  [MSG_SPLIT_PRIMARY]         = msg_split_primary,
  [MSG_SPLIT_MENU]            = msg_split_menu,
  [MSG_TAB_SELECT]            = msg_tab_select,
  [MSG_TAB_CLOSE]             = msg_tab_close,
  [MSG_TAB_MOVE]              = msg_tab_move,
  [MSG_TAB_ADD]               = msg_tab_add,
  [MSG_DIALOG_OPEN]           = msg_dialog_open,
  [MSG_DIALOG_RESULT]         = msg_dialog_result,
  [MSG_LIST_SELECT]           = msg_list_select,
  [MSG_MULTI_SELECT]          = msg_multi_select,
  [MSG_GRID_SELECT]           = msg_grid_select,
  [MSG_LISTBOX_SELECT]        = msg_listbox_select,
  [MSG_DET_SORT]              = msg_det_sort,
  [MSG_DET_RESIZE]            = msg_det_resize,
  [MSG_DET_FIT]               = msg_det_fit,
  [MSG_DET_REORDER]           = msg_det_reorder,
  [MSG_DET_SCROLL]            = msg_det_scroll,
  [MSG_DET_CTX]               = msg_det_ctx,
  [MSG_CB_ACTION]             = msg_cb_action,
  [MSG_CB_OPEN]               = msg_cb_open,
  [MSG_CB_FAV]                = msg_cb_fav,
  [MSG_CB_BOLD]               = msg_cb_bold,
  [MSG_FLIP_SELECT]           = msg_flip_select,
  [MSG_ASB_TEXT]              = msg_asb_text,
  [MSG_ASB_QUERY]             = msg_asb_query,
  [MSG_ASB_CHOSEN]            = msg_asb_chosen,
  [MSG_RADIO_BUTTONS]         = msg_radio_buttons,
  [MSG_RATING]                = msg_rating,
  [MSG_TOGGLE_SPLIT]          = msg_toggle_split,
  [MSG_TOGGLE_SPLIT_CLICK]    = msg_toggle_split_click,
  [MSG_TOGGLE_SPLIT_MENU]     = msg_toggle_split_menu,
  [MSG_BREADCRUMB]            = msg_breadcrumb,
  [MSG_SELECTOR_BAR]          = msg_selector_bar,
  [MSG_SEGMENTED_LABELED]     = msg_segmented_labeled,
  [MSG_SEGMENTED_ICONS]       = msg_segmented_icons,
  [MSG_SEGMENTED_PLAIN]       = msg_segmented_plain,
  [MSG_SEGMENTED_VERTICAL]    = msg_segmented_vertical,
  [MSG_SEGMENTED_PIVOT]       = msg_segmented_pivot,
  [MSG_SEGMENTED_BUTTON]      = msg_segmented_button,
  [MSG_SEGMENTED_RANGES]      = msg_segmented_ranges,
  [MSG_SETTINGS_SWITCH]       = msg_settings_switch,
  [MSG_SETTINGS_COMBO]        = msg_settings_combo,
  [MSG_SETTINGS_CLICK]        = msg_settings_click,
  [MSG_SETTINGS_EXPAND]       = msg_settings_expand,
  [MSG_SETTINGS_CHECK]        = msg_settings_check,
  [MSG_CLICK_PRESS]           = msg_click_press,
  [MSG_CLICK_HOVER]           = msg_click_hover,
  [MSG_COMBO_DROP_FONT]       = msg_combo_drop_font,
  [MSG_RATING_GLYPH]          = msg_rating_glyph,
  [MSG_PAGER_NUMBER]          = msg_pager_number,
  [MSG_PAGER_COMBO]           = msg_pager_combo,
  [MSG_BREADCRUMB_DEEP]       = msg_breadcrumb_deep,
  [MSG_EXPAND_CHECK]          = msg_expand_check,
  [MSG_TB_SLOTS]              = msg_tb_slots,
  [MSG_TOGGLESWITCH_CUSTOM]   = msg_toggle_work,
  [MSG_SETTINGS_RESET]        = msg_settings_reset,
  [MSG_TIP_OPEN]              = msg_tip_open,
  [MSG_TIP_CLOSE]             = msg_tip_close,
  [MSG_TIP_ACTION]            = msg_tip_action,
  [MSG_TREE_SELECT]           = msg_tree_select,
  [MSG_TREE_EXPAND]           = msg_tree_expand,
  [MSG_TREE_INVOKE]           = msg_tree_invoke,
  [MSG_ITEMS_SELECT]          = msg_items_select,
  [MSG_ITEMS_INVOKE]          = msg_items_invoke,
  [MSG_REFRESH]               = msg_refresh,
  [MSG_REFRESH_DONE]          = msg_refresh_done,
  [MSG_PP_BADGE]              = msg_pp_badge,
  [MSG_PP_GROUP]              = msg_pp_group,
  [MSG_PAGER_SELECT]          = msg_pager_select,
  [MSG_SPLIT_TOGGLE]          = msg_split_toggle,
  [MSG_SPLIT_OPEN]            = msg_split_open,
  [MSG_SPLIT_MODE]            = msg_split_mode,
  [MSG_SPLIT_PLACE]           = msg_split_place,
  [MSG_SPLIT_OPENLEN]         = msg_split_openlen,
  [MSG_SPLIT_COMPACTLEN]      = msg_split_compactlen,
  [MSG_SPLIT_NAV]             = msg_split_nav,
  [MSG_TB_BACK]               = msg_tb_back,
  [MSG_TB_PANE]               = msg_tb_pane,
  [MSG_CHECK_TRI]             = msg_check_tri,
  [MSG_SLIDER_VERT]           = msg_slider_vert,
  [MSG_SLIDER_RANGE]          = msg_slider_range,
  [MSG_COMBO_EDIT]            = msg_combo_edit,
  [MSG_COMBO_SUBMIT]          = msg_combo_submit,
  [MSG_DD_HOVER]              = msg_dd_hover,
  [MSG_DD_FILES]              = msg_dd_drop,
  [MSG_DD_TEXT]               = msg_dd_drop,
  [MSG_DD_DONE]               = msg_dd_done,
  [MSG_BACKDROP]              = msg_backdrop,
  [MSG_RTL]                   = msg_rtl,
  [MSG_NAV_STYLE]             = msg_nav_style,
  [MSG_NAV_DEMO]              = msg_nav_demo,
  [MSG_NAV_DEMO_HIDE]         = msg_nav_demo_hide,
  [MSG_NAV_DEMO_PICK]         = msg_nav_demo_pick,
  [MSG_NAV_DEMO_MODE]         = msg_nav_demo_mode,
  [MSG_NAV_DEMO_HIDE_HEADER]  = msg_nav_demo_hide_header,
  [MSG_CONTROL_SEARCH_TEXT]   = msg_control_search_text,
  [MSG_CONTROL_SEARCH_QUERY]  = msg_control_search_query,
  [MSG_MOTION_IMP_STATE]      = msg_motion_imp_state,
  [MSG_MOTION_IMP_MASK]       = msg_motion_imp_mask,
  [MSG_MOTION_ENTER_KIND]     = msg_motion_enter_kind,
  [MSG_MOTION_ITEM_ADD]       = msg_motion_item_add,
  [MSG_MOTION_ITEM_REMOVE]    = msg_motion_item_remove,
  [MSG_MOTION_ITEM_SHUFFLE]   = msg_motion_item_shuffle,
  [MSG_MOTION_FRAME_KIND]     = msg_motion_frame_kind,
  [MSG_MOTION_FRAME_STEP]     = msg_motion_frame_step,
  [MSG_MOTION_CONN_KIND]      = msg_motion_conn_kind,
  [MSG_MOTION_CONN_TOGGLE]    = msg_motion_conn_toggle,
  [MSG_MOTION_REDUCED]        = msg_motion_reduced,
  [MSG_MULTI_RANGES]          = msg_multi_ranges,
  [MSG_MULTI_PRESET]          = msg_multi_preset,
  [MSG_SHAPE_STRETCH]         = msg_shape_stretch,
  [MSG_TB_SEL_TEXT]           = msg_tb_sel_text,
  [MSG_TB_SEL_CHANGE]         = msg_tb_sel_change,
  [MSG_TB_SEL_FIVE]           = msg_tb_sel_five,
  [MSG_TB_PASTE]              = msg_tb_paste,
  [MSG_COMBO_OPEN]            = msg_combo_open,
  [MSG_COMBO_OPEN_TOGGLE]     = msg_combo_open_toggle,
  [MSG_ASB_OPEN]              = msg_asb_open,
  [MSG_RADIO_A0]              = msg_radio_ga,
  [MSG_RADIO_A1]              = msg_radio_ga,
  [MSG_RADIO_B0]              = msg_radio_gb,
  [MSG_RADIO_B1]              = msg_radio_gb,
  [MSG_SLIDER_REV]            = msg_slider_rev,
  [MSG_SLIDER_DRAG_START]     = msg_slider_drag_start,
  [MSG_SLIDER_DRAG_END]       = msg_slider_drag_end,
  [MSG_SCROLL_DONE]           = msg_scroll_done,
  [MSG_TREE_LAZY_EXPAND]      = msg_tree_lazy_expand,
  [MSG_PIPS_WRAP]             = msg_pips_wrap,
  [MSG_PIPS_ENDLESS]          = msg_pips_endless,
  [MSG_NAV_DEMO_BACK]         = msg_nav_demo_back,
  [MSG_NAV_DEMO_FWD]          = msg_nav_demo_fwd,
  [MSG_NAV_DEMO_HIDE_TOGGLE]  = msg_nav_demo_hide_toggle,
  [MSG_NAV_DEMO_NARROW_PANE]  = msg_nav_demo_narrow_pane,
  [MSG_NAV_DEMO_FOLLOW_FOCUS] = msg_nav_demo_follow_focus,
  [MSG_NAV_DEMO_EXPAND]       = msg_nav_demo_expand,
  [MSG_NAV_DEMO_PANE_EVT]     = msg_nav_demo_pane_evt,
  [MSG_NAV_DEMO_DISPLAY]      = msg_nav_demo_display,
  [MSG_MENU_WRAP]             = msg_menu_wrap,
  [MSG_MENU_ZOOM]             = msg_menu_zoom,
  [MSG_FLYOUT_OPENED]         = msg_flyout_opened,
  [MSG_FLYOUT_CLOSE]          = msg_flyout_close,
  [MSG_FLYOUT_EVT]            = msg_flyout_evt,
  [MSG_TOOLTIP_EVT]           = msg_tooltip_evt,
  [MSG_DIALOG_PRIMARY_EN]     = msg_dialog_primary_en,
  [MSG_DIALOG_FULL]           = msg_dialog_full,
  [MSG_DIALOG_LOCK]           = msg_dialog_lock,
  [MSG_DIALOG_CLOSING]        = msg_dialog_closing,
  [MSG_TIP_HERO_PLACE]        = msg_tip_hero_place,
  [MSG_TIP_UNCONSTRAIN]       = msg_tip_unconstrain,
  [MSG_BAR_CUSTOM_TOGGLE]     = msg_bar_custom_toggle,
  [MSG_BAR_ICON_VIS]          = msg_bar_icon_vis,
  [MSG_BAR_ACTION]            = msg_bar_action,
  [MSG_EXPAND_UP]             = msg_expand_up,
  [MSG_EXPAND_EXPANDING]      = msg_expand_expanding,
  [MSG_EXPAND_COLLAPSED]      = msg_expand_collapsed,
  [MSG_SPLIT_SCRIM]           = msg_split_scrim,
  [MSG_SPLIT_EVT]             = msg_split_evt,
  [MSG_DATE_CLEAR]            = msg_date_clear,
  [MSG_TIME_CLEAR]            = msg_time_clear,
  [MSG_CAL_PRESET]            = msg_cal_preset,
  [MSG_CAL_CLEAR]             = msg_cal_clear,
  [MSG_CAL_DISPLAY]           = msg_cal_display,
  [MSG_CAL_LOAD]              = msg_cal_load,
  [MSG_COLOR_RING]            = msg_color_ring,
  [MSG_COLOR_RING_SHAPE]      = msg_color_ring_shape,
  [MSG_COLOR_HIDE_SPEC]       = msg_color_hide_spec,
  [MSG_CB_OPENING]            = msg_cb_opening,
  [MSG_CB_OPENED]             = msg_cb_opened,
  [MSG_CB_CLOSING]            = msg_cb_closing,
  [MSG_CB_CLOSED]             = msg_cb_closed,
  [MSG_CB_OVERFLOW]           = msg_cb_overflow,
  [MSG_CB_FLYOUT_ITEM]        = msg_cb_flyout_item,
  [MSG_CB_FILTER]             = msg_cb_filter,
  [MSG_DET_TOGGLE_COL]        = msg_det_toggle_col,
  [MSG_DET_FIT_ALL]           = msg_det_fit_all,
};

void gallery_model_update(Model *m, XtkMsg msg) {
	if (( unsigned ) msg.tag >= sizeof(k_msg_fn) / sizeof(k_msg_fn [0])) return;
	GalleryMsgFn fn = k_msg_fn [msg.tag];
	if (fn) fn(m, msg);
}

char const *gallery_dd_prompt(Model const *m) {
	return m->dd_hover ? "Release to drop." : "Drag files from Explorer or text from another app onto this card.";
}

char const *gallery_dd_result(Model const *m) {
	if (!m->dd_drop) return "Nothing dropped yet.";
	return m->dd_drop;
}

char const *gallery_dd_completed(Model const *m) {
	static char const *const lines []
	  = {"Last drag was cancelled.", "Last drag was copied.", "Last drag was moved.", "Last drag was linked."};
	if (m->dd_done < 0 || m->dd_done > 3) return "Drag a card into Explorer, another app, or the target above.";
	return lines [m->dd_done];
}
