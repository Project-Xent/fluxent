#ifndef GALLERY_MODEL_H
#define GALLERY_MODEL_H

#include <xtk/xtk.h>
#include <stdbool.h>

#define GALLERY_MODEL_VERSION 3u

enum
{
	PAGE_HOME = 0,
	PAGE_SEP_1,
	PAGE_CAT_BASIC,
	PAGE_BUTTON,
	PAGE_SPLIT,
	PAGE_TOGGLE_SPLIT,
	PAGE_CHECKBOX,
	PAGE_COLOR_PICKER,
	PAGE_COMBO,
	PAGE_RADIO,
	PAGE_RADIO_BUTTONS,
	PAGE_RATING,
	PAGE_SLIDER,
	PAGE_TOGGLE,
	PAGE_CAT_COLLECTIONS,
	PAGE_FLIPVIEW,
	PAGE_GRIDVIEW,
	PAGE_ITEMS_VIEW,
	PAGE_LISTVIEW,
	PAGE_LISTBOX,
	PAGE_PULL_REFRESH,
	PAGE_DETAILS,
	PAGE_TREE_VIEW,
	PAGE_CAT_DATETIME,
	PAGE_CALENDAR,
	PAGE_DATE_PICKER,
	PAGE_TIME_PICKER,
	PAGE_LOOPING,
	PAGE_CAT_LAYOUT,
	PAGE_EXPANDER,
	PAGE_SETTINGS_CONTROLS,
	PAGE_SPLIT_VIEW,
	PAGE_PAGER,
	PAGE_SCROLL_BAR,
	PAGE_CAT_MEDIA,
	PAGE_IMAGE,
	PAGE_PERSON_PICTURE,
	PAGE_SHAPES,
	PAGE_MOTION,
	PAGE_CAT_MENUS,
	PAGE_COMMANDBAR,
	PAGE_MENUS,
	PAGE_DIALOG,
	PAGE_TEACHING_TIP,
	PAGE_CAT_NAVIGATION,
	PAGE_BREADCRUMB,
	PAGE_NAVIGATION_VIEW,
	PAGE_SEGMENTED,
	PAGE_SELECTOR_BAR,
	PAGE_TABVIEW,
	PAGE_CAT_STATUS,
	PAGE_BADGE,
	PAGE_INFOBAR,
	PAGE_PROGRESS,
	PAGE_TOOLTIP,
	PAGE_CAT_TEXT,
	PAGE_AUTOSUGGEST,
	PAGE_NUMBERBOX,
	PAGE_TYPOGRAPHY,
	PAGE_TEXTBOX,
	PAGE_CAT_WINDOWING,
	PAGE_TITLE_BAR,
	PAGE_MATERIALS,
	PAGE_DRAG_DROP,
	PAGE_SETTINGS,
	PAGE_COUNT,
};

extern XtkNavItemDesc const kNavItems [PAGE_COUNT];
extern char const *const    kCategoryBlurbs [PAGE_COUNT];

enum
{
	GALLERY_NAV_DEMO_MODES       = 5,
	GALLERY_NAV_DEMO_ITEMS       = 6,
	GALLERY_NAV_DEMO_ITEMS_LAZY  = 8,
	GALLERY_NAV_DEMO_HOME        = 1,
	GALLERY_NAV_DEMO_CHILDREN    = 3,
	GALLERY_NAV_DEMO_CHILD_COUNT = GALLERY_NAV_DEMO_ITEMS_LAZY - GALLERY_NAV_DEMO_ITEMS,
};

enum
{
	GALLERY_SEG_LABELED = 0,
	GALLERY_SEG_ICONS,
	GALLERY_SEG_PLAIN,
	GALLERY_SEG_VERTICAL,
	GALLERY_SEG_PIVOT,
	GALLERY_SEG_BUTTON,
	GALLERY_SEG_COUNT,
};

extern char const *const    kNavDemoModes [GALLERY_NAV_DEMO_MODES];
extern XtkNavPaneMode const kNavDemoPaneModes [GALLERY_NAV_DEMO_MODES];
extern XtkNavItemDesc const kNavDemoItems [GALLERY_NAV_DEMO_ITEMS];
int gallery_nav_demo_items(bool lazy_loaded, bool lazy_expanded, XtkNavItemDesc out [GALLERY_NAV_DEMO_ITEMS_LAZY]);
extern char const *const  kNavDemoSuggestions [2];
char const               *gallery_nav_demo_title(int selected, bool lazy_loaded);

typedef struct FluxWindow FluxWindow;
int                       gallery_backdrop_load(void);
void                      gallery_backdrop_apply(FluxWindow *win, int backdrop);

enum
{
	MSG_NONE = 0,
	MSG_NAV,
	MSG_CLICK,
	MSG_BUTTON_DISABLE,
	MSG_CHECK_A,
	MSG_CHECK_B,
	MSG_RADIO_0,
	MSG_RADIO_1,
	MSG_RADIO_2,
	MSG_COMBO,
	MSG_COMBO_FONT,
	MSG_SLIDER_BASIC,
	MSG_SLIDER_STEP,
	MSG_SLIDER_TICK,
	MSG_SCROLLBAR_V,
	MSG_SCROLLBAR_H,
	MSG_LOOPING,
	MSG_DATE_PICKER,
	MSG_TIME_PICKER,
	MSG_TIME_PICKER_24,
	MSG_CALENDAR,
	MSG_CALENDAR_MULTI,
	MSG_COLOR_PICKER,
	MSG_COLOR_ALPHA,
	MSG_LIGHT,
	MSG_NAME,
	MSG_PASSWORD,
	MSG_NOTES,
	MSG_QUANTITY,
	MSG_BAR_CLOSE,
	MSG_BARS_RESET,
	MSG_BADGE_DELTA,
	MSG_PROGRESS,
	MSG_INDETERMINATE,
	MSG_MENU,
	MSG_REPEAT,
	MSG_EXPAND,
	MSG_SPLIT_PRIMARY,
	MSG_SPLIT_MENU,
	MSG_TAB_SELECT,
	MSG_TAB_CLOSE,
	MSG_TAB_MOVE,
	MSG_TAB_ADD,
	MSG_DIALOG_OPEN,
	MSG_DIALOG_RESULT,
	MSG_LIST_SELECT,
	MSG_MULTI_SELECT,
	MSG_GRID_SELECT,
	MSG_LISTBOX_SELECT,
	MSG_FLIP_SELECT,
	MSG_ASB_TEXT,
	MSG_ASB_QUERY,
	MSG_ASB_CHOSEN,
	MSG_RADIO_BUTTONS,
	MSG_RATING,
	MSG_TOGGLE_SPLIT,
	MSG_TOGGLE_SPLIT_CLICK,
	MSG_TOGGLE_SPLIT_MENU,
	MSG_BREADCRUMB,
	MSG_SELECTOR_BAR,
	MSG_TIP_OPEN,
	MSG_TIP_CLOSE,
	MSG_TIP_ACTION,
	MSG_TREE_SELECT,
	MSG_TREE_EXPAND,
	MSG_TREE_INVOKE,
	MSG_ITEMS_SELECT,
	MSG_ITEMS_INVOKE,
	MSG_REFRESH,
	MSG_REFRESH_DONE,
	MSG_PP_BADGE,
	MSG_PP_GROUP,
	MSG_PAGER_SELECT,
	MSG_SPLIT_TOGGLE,
	MSG_SPLIT_OPEN,
	MSG_SPLIT_MODE,
	MSG_SPLIT_PLACE,
	MSG_SPLIT_OPENLEN,
	MSG_SPLIT_COMPACTLEN,
	MSG_SPLIT_NAV,
	MSG_TB_BACK,
	MSG_TB_PANE,
	MSG_CHECK_TRI,
	MSG_SLIDER_VERT,
	MSG_SLIDER_RANGE,
	MSG_COMBO_EDIT,
	MSG_COMBO_SUBMIT,
	MSG_DET_SORT,
	MSG_DET_RESIZE,
	MSG_DET_FIT,
	MSG_DET_REORDER,
	MSG_DET_SCROLL,
	MSG_DET_CTX,
	MSG_CB_ACTION,
	MSG_CB_OPEN,
	MSG_CB_FAV,
	MSG_CB_BOLD,
	MSG_DD_HOVER,
	MSG_DD_FILES,
	MSG_DD_TEXT,
	MSG_DD_DONE,
	MSG_BACKDROP,
	MSG_RTL,
	MSG_NAV_STYLE,
	MSG_NAV_DEMO,
	MSG_NAV_DEMO_HIDE,
	MSG_NAV_DEMO_PICK,
	MSG_NAV_DEMO_MODE,
	MSG_NAV_DEMO_HIDE_HEADER,
	MSG_CONTROL_SEARCH_TEXT,
	MSG_CONTROL_SEARCH_QUERY,
	MSG_MOTION_IMP_STATE,
	MSG_MOTION_IMP_MASK,
	MSG_MOTION_ENTER_KIND,
	MSG_MOTION_ITEM_ADD,
	MSG_MOTION_ITEM_REMOVE,
	MSG_MOTION_ITEM_SHUFFLE,
	MSG_MOTION_FRAME_KIND,
	MSG_MOTION_FRAME_STEP,
	MSG_MOTION_CONN_KIND,
	MSG_MOTION_CONN_TOGGLE,
	MSG_MOTION_REDUCED,
	MSG_MULTI_RANGES,
	MSG_MULTI_PRESET,
	MSG_SHAPE_STRETCH,
	MSG_TB_SEL_TEXT,
	MSG_TB_SEL_CHANGE,
	MSG_TB_SEL_FIVE,
	MSG_TB_PASTE,
	MSG_COMBO_OPEN,
	MSG_COMBO_OPEN_TOGGLE,
	MSG_ASB_OPEN,
	MSG_RADIO_A0,
	MSG_RADIO_A1,
	MSG_RADIO_B0,
	MSG_RADIO_B1,
	MSG_TOGGLESWITCH_CUSTOM,
	MSG_SLIDER_REV,
	MSG_SLIDER_DRAG_START,
	MSG_SLIDER_DRAG_END,
	MSG_SCROLL_DONE,
	MSG_TREE_LAZY_EXPAND,
	MSG_PIPS_WRAP,
	MSG_PIPS_ENDLESS,
	MSG_NAV_DEMO_BACK,
	MSG_NAV_DEMO_FWD,
	MSG_NAV_DEMO_HIDE_TOGGLE,
	MSG_NAV_DEMO_NARROW_PANE,
	MSG_NAV_DEMO_FOLLOW_FOCUS,
	MSG_NAV_DEMO_EXPAND,
	MSG_NAV_DEMO_PANE_EVT,
	MSG_NAV_DEMO_DISPLAY,
	MSG_MENU_WRAP,
	MSG_MENU_ZOOM,
	MSG_FLYOUT_OPENED,
	MSG_FLYOUT_CLOSE,
	MSG_FLYOUT_EVT,
	MSG_TOOLTIP_EVT,
	MSG_DIALOG_PRIMARY_EN,
	MSG_DIALOG_FULL,
	MSG_DIALOG_LOCK,
	MSG_DIALOG_CLOSING,
	MSG_TIP_HERO_PLACE,
	MSG_TIP_UNCONSTRAIN,
	MSG_BAR_CUSTOM_TOGGLE,
	MSG_BAR_ICON_VIS,
	MSG_BAR_ACTION,
	MSG_EXPAND_UP,
	MSG_EXPAND_EXPANDING,
	MSG_EXPAND_COLLAPSED,
	MSG_SPLIT_SCRIM,
	MSG_SPLIT_EVT,
	MSG_DATE_CLEAR,
	MSG_TIME_CLEAR,
	MSG_CAL_PRESET,
	MSG_CAL_CLEAR,
	MSG_CAL_DISPLAY,
	MSG_CAL_LOAD,
	MSG_COLOR_RING,
	MSG_COLOR_RING_SHAPE,
	MSG_COLOR_HIDE_SPEC,
	MSG_CB_OPENING,
	MSG_CB_OPENED,
	MSG_CB_CLOSING,
	MSG_CB_CLOSED,
	MSG_CB_OVERFLOW,
	MSG_CB_FLYOUT_ITEM,
	MSG_CB_FILTER,
	MSG_DET_TOGGLE_COL,
	MSG_DET_FIT_ALL,
	MSG_SEGMENTED_LABELED,
	MSG_SEGMENTED_ICONS,
	MSG_SEGMENTED_PLAIN,
	MSG_SEGMENTED_VERTICAL,
	MSG_SEGMENTED_PIVOT,
	MSG_SEGMENTED_BUTTON,
	MSG_SEGMENTED_RANGES,
	MSG_SETTINGS_SWITCH,
	MSG_SETTINGS_COMBO,
	MSG_SETTINGS_CLICK,
	MSG_SETTINGS_EXPAND,
	MSG_SETTINGS_CHECK,
	MSG_SETTINGS_RESET,
	MSG_CLICK_PRESS,
	MSG_CLICK_HOVER,
	MSG_COMBO_DROP_FONT,
	MSG_RATING_GLYPH,
	MSG_PAGER_NUMBER,
	MSG_PAGER_COMBO,
	MSG_BREADCRUMB_DEEP,
	MSG_EXPAND_CHECK,
	MSG_TB_SLOTS,
	MSG_DROPDOWN,
	MSG_COUNT,
};

#define BAR_COUNT            4
#define SETTINGS_SWITCHES    5
#define SETTINGS_CLICKS      4
#define DET_COLS             4
#define DET_ROWS             12
#define CB_COUNT             10
#define CONTROL_SEARCH_LIMIT 8

typedef struct Model {
	int           page;
	char          control_query [128];
	int           backdrop;
	bool          rtl;
	int           nav_style;
	int           clicks;
	int           clicks_press;
	int           clicks_hover;
	bool          button_disabled;
	bool          check_a;
	bool          check_b;
	int           radio;
	int           combo_sel;
	int           combo_font;
	int           combo_drop_font;
	float         slider_basic;
	float         slider_step;
	float         slider_tick;
	double        scrollbar_v;
	double        scrollbar_h;
	int           looping_sel;
	int           date_pick;
	int           time_pick;
	int           time_pick_24;
	int           cal_date;
	int           cal_multi [16];
	int           cal_multi_count;
	unsigned      color_pick;
	unsigned      color_alpha;
	bool          light_on;
	bool          work_on;
	char         *name;
	char         *password;
	int           pass_chars;
	char         *notes;
	int           note_chars;
	int           note_lines;
	double        quantity;
	bool          bar_open [BAR_COUNT];
	int           badge_value;
	float         progress;
	bool          indeterminate;
	int           menu_choice;
	int           drop_choice;
	int           repeats;
	bool          expanded;
	int           split_action;
	int           tab_ids [8];
	int           ntab;
	int           next_tab_id;
	int           tab_sel;
	int           tab_gen;
	bool          dialog_open;
	int           dialog_result;
	int           list_sel;
	int           multi_lead;
	XtkSelRange   multi_ranges [16];
	int           multi_nrange;
	int           multi_count;
	int           shape_stretch;
	int           grid_sel;
	int           listbox_sel;
	int           flip_page;
	char         *asb_text;
	int           asb_chosen;
	char         *asb_query;
	int           radio_buttons_sel;
	double        rating_value;
	double        rating_glyph;
	bool          toggle_split_checked;
	int           toggle_split_menu;
	int           breadcrumb_click;
	int           breadcrumb_deep;
	int           selector_sel;
	bool          tip_open;
	int           tip_actions;
	int           tip_close_reason;
	int           tree_sel;
	int           tree_invoke;
	bool          tree_docs_expanded;
	bool          tree_pictures_expanded;
	int           items_sel;
	int           items_invoke;
	bool          refresh_busy;
	int           refresh_count;
	int           pp_badge;
	bool          pp_group;
	int           pager_page;
	int           pager_number;
	int           pager_combo;
	bool          split_open;
	int           split_mode;
	bool          split_right;
	float         split_open_len;
	float         split_compact_len;
	int           split_nav;
	int           tb_back_clicks;
	int           tb_pane_clicks;
	bool          tb_slots;
	int           check_state;
	float         slider_vert;
	float         slider_range_lo;
	float         slider_range_hi;
	int           combo_edit_sel;
	char         *combo_submit;
	int           det_order [DET_COLS];
	float         det_width [DET_COLS];
	int           det_sort;
	bool          det_desc;
	float         det_scroll_x;
	int           det_ctx_row;
	int           det_ctx_action;
	int           cb_last;
	bool          cb_open;
	bool          cb_fav;
	bool          cb_bold;
	bool          dd_hover;
	bool          dd_files;
	char         *dd_drop;
	int           dd_done;
	char          dd_exe [1024];
	int           nav_demo_sel;
	bool          nav_demo_hide;
	int           nav_demo_mode;
	bool          nav_demo_hide_header;
	int           prev_page;
	int           motion_imp_step;
	uint32_t      motion_imp_mask;
	int           motion_theme_kind;
	int           motion_item_ids [8];
	int           motion_item_count;
	int           motion_item_next;
	int           motion_frame_page;
	int           motion_frame_kind;
	bool          motion_frame_back;
	int           motion_conn_kind;
	bool          motion_conn_detail;
	int           motion_reduced_override;
	char         *tb_sel_text;
	int           tb_sel_start;
	int           tb_sel_len;
	int           tb_sel_push;
	int           tb_paste_count;
	bool          combo_open;
	int           combo_open_push;
	bool          asb_open;
	int           radio_ga;
	int           radio_gb;
	float         slider_rev;
	bool          slider_dragging;
	int           slider_drags;
	int           scroll_done;
	bool          tree_lazy_loaded;
	bool          tree_lazy_expanded;
	int           pips_wrap_sel;
	int           pips_endless_sel;
	XtkFrameStack nav_frame;
	bool          nav_demo_hide_toggle;
	bool          nav_demo_narrow_pane;
	bool          nav_demo_follow_focus;
	bool          nav_demo_lazy_loaded;
	bool          nav_demo_lazy_expanded;
	int           nav_demo_pane_evts;
	int           nav_demo_display;
	bool          menu_wrap;
	int           menu_zoom;
	bool          flyout_open;
	int           flyout_evts;
	int           tooltip_evts;
	bool          dialog_primary_en;
	bool          dialog_full;
	bool          dialog_lock;
	int           dialog_closings;
	int           tip_hero_place;
	bool          tip_unconstrain;
	bool          bar_custom_open;
	bool          bar_icon_vis;
	int           bar_actions;
	bool          expanded_up;
	bool          expand_check;
	int           expand_expanding;
	int           expand_collapsed;
	bool          split_scrim;
	int           split_evts;
	bool          time_has;
	int           cal_display;
	int           cal_load_first;
	int           cal_load_last;
	int32_t       cal_load_off [128];
	int           cal_load_count;
	unsigned      color_ring;
	bool          color_box_shape;
	bool          color_hide_spec;
	char const   *cb_stage;
	int           cb_evts;
	int           cb_ovf_action;
	int           cb_ovf_count;
	int           cb_flyout_choice;
	char         *cb_filter;
	bool          det_hidden [DET_COLS];
	int           segmented_sel [GALLERY_SEG_COUNT];
	XtkSelRange   segmented_ranges [4];
	int           segmented_nrange;
	bool          settings_switch [SETTINGS_SWITCHES];
	int           settings_combo;
	int           settings_clicks [SETTINGS_CLICKS];
	bool          settings_expanded;
	bool          settings_check;
} Model;

void                     gallery_model_init(Model *m);

extern char const *const kDetHeaders [DET_COLS];
extern char const *const kCbCommands [CB_COUNT];

char const              *gallery_dd_prompt(Model const *m);
char const              *gallery_dd_result(Model const *m);
char const              *gallery_dd_completed(Model const *m);
char const              *gallery_det_cell(int row, int col);
void                     gallery_det_rows(Model const *m, int out [DET_ROWS]);
float                    gallery_det_fit(int col);
float                    gallery_det_total_w(Model const *m);
void                     gallery_model_update(Model *m, XtkMsg msg);
int                      gallery_search_items(char const *query, char const *out [CONTROL_SEARCH_LIMIT]);

#endif
