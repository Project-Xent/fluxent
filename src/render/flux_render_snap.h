#ifndef FLUX_RENDER_SNAPSHOT_H
#define FLUX_RENDER_SNAPSHOT_H

#include <fluxent/flux_node_store.h>
#include "controls/behavior/flux_calendar.h"
#include "controls/behavior/flux_color_picker.h"
#include "controls/state/flux_component_state.h"
#include "controls/state/flux_title_bar_state.h"
#include "store/flux_node_rec.h"
#include "controls/flux_field.h"

typedef struct FluxEditSnap {
	uint32_t       cursor_position;
	uint32_t       selection_start, selection_end;
	float          scroll_offset_x;
	float          scroll_offset_y;
	wchar_t const *composition_text;
	uint32_t       composition_length, composition_cursor;
	FluxColor      selection_color;
	bool           readonly;
	bool           multiline;
	uint8_t        text_align;
} FluxEditSnap;

typedef enum FluxItemTextColor
{
	FLUX_ITEM_TEXT_INHERIT,
	FLUX_ITEM_TEXT_BUTTON,
	FLUX_ITEM_TEXT_WINDOW,
	FLUX_ITEM_TEXT_HIGHLIGHT,
	FLUX_ITEM_TEXT_DISABLED,
} FluxItemTextColor;

typedef struct FluxTextSnap {
	char const       *text_content;
	char const       *font_family;
	FluxColor         text_color;
	FluxFontWeight    font_weight;
	XentFontSlant     slant;
	uint8_t           decorations;
	FluxTextAlign     text_alignment;
	FluxTextVAlign    text_vert_alignment;
	uint8_t           max_lines;
	XentTextTrim      trim;
	uint32_t          selection_start;
	uint32_t          selection_end;
	bool              word_wrap;
	bool              selectable;
	FluxItemTextColor item_color;
} FluxTextSnap;

typedef struct FluxFontIconSnap {
	char const    *glyph;
	char const    *font_family;
	FluxColor      color;
	FluxFontWeight font_weight;
	bool           mirrored_when_rtl;
} FluxFontIconSnap;

typedef struct FluxButtonSnap {
	char const     *label;
	char const     *text_content;
	char const     *icon_name;
	FluxColor       text_color;
	FluxButtonStyle button_style;
	bool            picker_flyout_button;
	bool            text_control_button;
	bool            teaching_tip_close;
	bool            suggest_query;
	bool            navigation_back;
	bool            is_checked;
	bool            split_open;
	bool            split_secondary_pressed;
	bool            split_key_pressed;
} FluxButtonSnap;

typedef struct FluxCheckSnap {
	char const    *label;
	FluxCheckState check_state;
} FluxCheckSnap;

typedef struct FluxSwitchSnap {
	char const    *label;
	char const    *on_text;
	char const    *off_text;
	FluxCheckState check_state;
	bool           trailing;
	bool           dragging;
	float          knob;
} FluxSwitchSnap;

typedef struct FluxSliderSnap {
	float   min_value;
	float   max_value;
	float   current_value;
	float   step;
	float   slider_intermediate;
	float   slider_tick_frequency;
	uint8_t slider_tick_placement;
	bool    vertical;
	bool    reversed;
	bool    color_picker;
	bool    is_range;
	bool    thumb_held;
	uint8_t active_thumb;
	float   range_value [2];
	float   range_live [2];
} FluxSliderSnap;

typedef struct FluxTextBoxSnap {
	char const  *text_content;
	char const  *placeholder;
	char const  *font_family;
	FluxColor    text_color;
	FluxEditSnap edit;
	bool         is_checked;
	uint8_t      reveal;
	uint32_t     mask_char;
	uint8_t      nb_spin_placement;
	bool         nb_up_enabled;
	bool         nb_down_enabled;
	int          nb_spin_direction;
	bool         combo_editor;
	bool         suggest_editor;
	float        query_reserve;
	XentNodeId   combo_owner;
} FluxTextBoxSnap;

typedef struct FluxProgressSnap {
	float      min_value;
	float      max_value;
	float      current_value;
	bool       indeterminate;
	uint8_t    state;
	bool       inactive;
	XentInsets padding;
} FluxProgressSnap;

typedef struct FluxImageSnap {
	char const      *text_content;
	FluxImageStretch stretch;
	uint32_t         frame;
	XentInsets       nine;
} FluxImageSnap;

typedef struct FluxInfoBadgeSnap {
	char const       *icon_name;
	int32_t           value;
	FluxInfoBadgeMode mode;
} FluxInfoBadgeSnap;

typedef struct FluxInfoBarSnap {
	char const         *label;
	char const         *text_content;
	char const         *action_text;
	FluxInfoBarLayout   layout;
	uint32_t            icon_glyph;
	FluxInfoBarSeverity severity;
	bool                is_closable;
	bool                icon_visible;
} FluxInfoBarSnap;

typedef struct FluxComboSnap {
	char const *text_content;
	char const *placeholder;
	bool        is_checked;
	bool        editable;
	bool        edit_active;
} FluxComboSnap;

typedef struct FluxScrollSnap {
	float            x, y;
	float            origin_x, origin_y;
	float            content_w, content_h;
	FluxScrollBarVis h_vis, v_vis;
	uint8_t          mouse_over;
	float            mouse_local_x, mouse_local_y;
	uint8_t          drag_axis;
	uint8_t          v_up_pressed, v_dn_pressed;
	uint8_t          h_lf_pressed, h_rg_pressed;
	double           last_activity_time;
} FluxScrollSnap;

typedef struct FluxScrollBarSnap {
	float   value, minimum, maximum, viewport;
	uint8_t orientation;
	uint8_t indicator_mode;
	uint8_t dragging;
	uint8_t dec_pressed, inc_pressed;
	uint8_t large_dec_pressed, large_inc_pressed;
} FluxScrollBarSnap;

typedef struct FluxLoopingSnap {
	uint8_t buttons_shown;
	uint8_t up_pressed;
	uint8_t down_pressed;
} FluxLoopingSnap;

typedef struct FluxLoopingItemSnap {
	char const *label;
	bool        selected;
	bool        accent;
	bool        left;
	float       band_y;
	float       band_h;
} FluxLoopingItemSnap;

typedef struct FluxTabSnap {
	char const *label;
	char const *icon_name;
	uint8_t     tab_kind;
	bool        is_checked;
	bool        tab_separator;
	bool        tab_closable;
	bool        tab_peer_hot;
	bool        tab_owner_disabled;
	bool        tab_dragging;
} FluxTabSnap;

typedef struct FluxNavSnap {
	char const *label;
	char const *icon_name;
	char const *badge_icon;
	int32_t     nav_badge_value;
	float       nav_ind_scale;
	float       nav_ind_offset;
	float       nav_ind_opacity;
	float       nav_header_opacity;
	float       nav_shadow_opacity;
	float       nav_content_x;
	float       nav_content_y;
	bool        nav_is_pane;
	bool        nav_pane_solid;
	bool        nav_top;
	uint8_t     nav_item_kind;
	uint8_t     nav_place;
	uint8_t     nav_depth;
	uint8_t     nav_badge_mode;
	bool        nav_has_badge;

	bool        nav_ind_horizontal;
	bool        nav_has_children;
	bool        nav_expanded;
	bool        is_checked;
} FluxNavSnap;

typedef struct FluxMenuSnap {
	char const *label;
	bool        is_checked;
} FluxMenuSnap;

typedef struct FluxExpanderSnap {
	bool is_checked;
	bool up;
	bool settings;
	bool hovered;
} FluxExpanderSnap;

typedef struct FluxSegmentedItemSnap {
	char const *text;
	char const *icon;
	float       text_w;
	uint8_t     style;
	uint8_t     layout;
	bool        vertical;
	bool        selected;
	bool        first;
	bool        last;
} FluxSegmentedItemSnap;

typedef struct FluxSettingsCardSnap {
	bool hovered;
	bool pressed;
	bool enabled;
	bool item;
	bool first;
	bool last;
} FluxSettingsCardSnap;

typedef struct FluxSettingsPartSnap {
	char const *text;
	uint8_t     kind;
	bool        hovered;
	bool        pressed;
	bool        enabled;
} FluxSettingsPartSnap;

typedef struct FluxSelectorItemSnap {
	char const *text;
	uint32_t    icon_glyph;
	bool        selected;
	float       pill_t;
} FluxSelectorItemSnap;

typedef struct FluxBreadcrumbSnap {
	char const *label;
	bool        is_ellipsis;
	bool        is_last;
	bool        show_chevron;
	float       content_w;
} FluxBreadcrumbSnap;

typedef struct FluxRatingSnap {
	double      value;
	double      hover_value;
	double      placeholder_value;
	int         max_rating;
	float       star_size;
	float       item_spacing;
	uint32_t    glyph [FLUX_RATING_ICONS];
	char const *image [FLUX_RATING_ICONS];
	char const *caption;
	bool        is_read_only;
} FluxRatingSnap;

typedef struct FluxListItemSnap {
	uint8_t kind;
	bool    is_selected;
	bool    multi;
} FluxListItemSnap;

typedef struct FluxTreeItemSnap {
	char const *label;
	uint32_t    glyph;
	uint32_t    chev_open;
	uint32_t    chev_closed;
	int16_t     depth;
	uint8_t     sel_state;
	uint8_t     flags;
	float       cell_x;
	float       cell_w;
} FluxTreeItemSnap;

typedef struct FluxFlipSnap {
	bool    vertical;
	bool    prev_enabled;
	bool    next_enabled;
	bool    buttons_alive;
	uint8_t pressed_btn;
} FluxFlipSnap;

typedef struct FluxPipsSnap {
	int     selected;
	int     window_start;
	int     visible;
	bool    vertical;
	bool    prev_enabled;
	bool    next_enabled;
	uint8_t prev_vis;
	uint8_t next_vis;
	int     pressed_pip;
	uint8_t pressed_nav;
	uint8_t focus;
	int     focus_pip;
} FluxPipsSnap;

typedef struct FluxRefreshSnap {
	int   state;
	int   direction;
	float interaction_ratio;
	float threshold_ratio;
	float visualizer_size;
	float glyph_angle;
	float glyph_opacity;
	float glyph_scale;
} FluxRefreshSnap;

typedef struct FluxPagerSnap {
	int     count;
	int     selected;
	uint8_t display_mode;
	uint8_t first_state;
	uint8_t prev_state;
	uint8_t next_state;
	uint8_t last_state;
	int32_t cells [12];
	uint8_t cell_count;
	int16_t pressed_elem;
	float   box_w;
	int8_t  focus_kind;
	int32_t focus_page;
} FluxPagerSnap;

typedef struct FluxSplitPaneSnap {
	bool    overlay;
	uint8_t placement;
	bool    divider;
	float   scrim_alpha;
} FluxSplitPaneSnap;

typedef struct FluxTitleBarSnap {
	char const       *title;
	char const       *subtitle;
	char const       *icon_glyph;
	char const       *icon_image;
	float             title_w;
	float             subtitle_w;
	int               pressed;
	int               focus_part;
	bool              show_back;
	bool              back_disabled;
	bool              show_pane_toggle;
	FluxTitleBarFrame frame;
	bool              maximized;
	bool              inactive;
} FluxTitleBarSnap;

typedef struct FluxPersonSnap {
	char const *initials;
	char const *image_path;
	char const *badge_glyph;
	char const *badge_image_path;
	int         badge_number;
	float       diameter;
	bool        is_group;
	bool        image_ready;
} FluxPersonSnap;

typedef struct FluxColItemSnap {
	char const *label;
	XentInsets  pad;
	uint8_t     align;
	uint8_t     sort;
	bool        sortable;
	bool        resizable;
	bool        has_content;
	uint8_t     press_part;
	uint8_t     focus_part;
	bool        hover;
	bool        pressed;
} FluxColItemSnap;

typedef struct FluxColHeaderSnap {
	bool            ghost;
	float           ghost_x;
	float           ghost_w;
	FluxColItemSnap item;
} FluxColHeaderSnap;

typedef struct FluxAppBarSnap {
	char const *label;
	char const *icon;
	uint8_t     kind;
	uint8_t     view;
	bool        checked;
	bool        chevron;
	float       label_h;
} FluxAppBarSnap;

typedef struct FluxCmdBarSnap {
	bool  open;
	bool  more_open;
	bool  minimal;
	float bg_y;
	float bg_h;
} FluxCmdBarSnap;

typedef struct FluxListSnap {
	bool     band;
	FluxRect rect;
} FluxListSnap;

typedef struct FluxComboItemSnap {
	char const *label;
	bool        selected;
	bool        focus;
	uint32_t    press_tick;
} FluxComboItemSnap;

typedef struct FluxSuggestItemSnap {
	char const *label;
	bool        highlight;
	float       alpha;
	float       slide;
} FluxSuggestItemSnap;

typedef struct FluxPartSnap {
	void const *owner;
	int         index;
} FluxPartSnap;

typedef struct FluxTeachTipSnap {
	void const *paint;
} FluxTeachTipSnap;

typedef struct FluxCanvasSnap {
	XentDl const *dl;
	uint64_t      rev;
} FluxCanvasSnap;

typedef struct FluxShapeSnap {
	void const *data;
	uint64_t    rev;
} FluxShapeSnap;

typedef struct FluxRenderSnap {
	uint64_t          id;
	FluxControlType   type;

	FluxColor         background;
	FluxColor         border_color;
	float             corner_radius;
	float             border_width;
	float             opacity;
	float             font_size;
	bool              rtl;
	char const       *locale;
	FluxDialogSurface dialog_surface;

	float             hover_local_x;
	float             hover_local_y;
	FluxFieldSnap     field;

	union
	{
		FluxTextSnap          text;
		FluxFontIconSnap      font_icon;
		FluxButtonSnap        button;
		FluxCheckSnap         check;
		FluxSwitchSnap        sw;
		FluxSliderSnap        slider;
		FluxTextBoxSnap       textbox;
		FluxProgressSnap      progress;
		FluxImageSnap         image;
		FluxInfoBadgeSnap     info_badge;
		FluxInfoBarSnap       info_bar;
		FluxComboSnap         combo;
		FluxScrollSnap        scroll;
		FluxScrollBarSnap     scroll_bar;
		FluxLoopingSnap       looping;
		FluxLoopingItemSnap   loop_item;
		FluxCalendarSnap      calendar;
		FluxColorPickerSnap   color_picker;
		FluxPickerSnap        picker;
		FluxPickerCardSnap    picker_card;
		FluxTabSnap           tab;
		FluxNavSnap           nav;
		FluxMenuSnap          menu;
		FluxExpanderSnap      expander;
		FluxRatingSnap        rating;
		FluxSelectorItemSnap  selector;
		FluxSegmentedItemSnap segmented;
		FluxSettingsCardSnap  settings_card;
		FluxSettingsPartSnap  settings_part;
		FluxBreadcrumbSnap    breadcrumb;
		FluxListItemSnap      list_item;
		FluxTreeItemSnap      tree_item;
		FluxFlipSnap          flip;
		FluxPipsSnap          pips;
		FluxRefreshSnap       refresh;
		FluxPersonSnap        person;
		FluxPagerSnap         pager;
		FluxSplitPaneSnap     split_pane;
		FluxTitleBarSnap      title_bar;
		FluxColItemSnap       col_item;
		FluxColHeaderSnap     col_header;
		FluxAppBarSnap        app_bar;
		FluxCmdBarSnap        cmd_bar;
		FluxListSnap          list;
		FluxTeachTipSnap      teach_tip;
		FluxComboItemSnap     combo_item;
		FluxSuggestItemSnap   suggest_item;
		FluxPartSnap          part;
		FluxCanvasSnap        canvas;
		FluxShapeSnap         shape;
	} u;
} FluxRenderSnap;

typedef struct FluxSnapCtx {
	FluxRenderSnap *snap;
	XentCtx const  *ctx;
	XentNodeId      node;
	void const     *data;
} FluxSnapCtx;

void                            flux_snap_breadcrumbitem(FluxSnapCtx const *ctx);
void                            flux_snap_teachtip(FluxSnapCtx const *ctx);
void                            flux_snap_comboitem(FluxSnapCtx const *ctx);
void                            flux_snap_suggestitem(FluxSnapCtx const *ctx);
void                            flux_snap_menupresenter(FluxSnapCtx const *ctx);
void                            flux_snap_menurow(FluxSnapCtx const *ctx);
void                            flux_snap_cmdovf(FluxSnapCtx const *ctx);
void                            flux_snap_cmdovfrow(FluxSnapCtx const *ctx);
void                            flux_snap_button(FluxSnapCtx const *ctx);
void                            flux_snap_splitbutton(FluxSnapCtx const *ctx);
void                            flux_snap_calendar(FluxSnapCtx const *ctx);
void                            flux_snap_checkboxlike(FluxSnapCtx const *ctx);
void                            flux_snap_colorpicker(FluxSnapCtx const *ctx);
void                            flux_snap_combobox(FluxSnapCtx const *ctx);
void                            flux_snap_expanderheader(FluxSnapCtx const *ctx);
void                            flux_snap_flipview(FluxSnapCtx const *ctx);
void                            flux_snap_hyperlink(FluxSnapCtx const *ctx);
void                            flux_snap_image(FluxSnapCtx const *ctx);
void                            flux_snap_infobadge(FluxSnapCtx const *ctx);
void                            flux_snap_infobar(FluxSnapCtx const *ctx);
void                            flux_snap_listitem(FluxSnapCtx const *ctx);
void                            flux_snap_looping(FluxSnapCtx const *ctx);
void                            flux_snap_loopingitem(FluxSnapCtx const *ctx);
void                            flux_snap_menubaritem(FluxSnapCtx const *ctx);
void                            flux_snap_navview(FluxSnapCtx const *ctx);
void                            flux_snap_navviewitem(FluxSnapCtx const *ctx);
void                            flux_snap_numberbox(FluxSnapCtx const *ctx);
void                            flux_snap_pager(FluxSnapCtx const *ctx);
void                            flux_snap_passwordbox(FluxSnapCtx const *ctx);
void                            flux_snap_personpicture(FluxSnapCtx const *ctx);
void                            flux_snap_picker(FluxSnapCtx const *ctx);
void                            flux_snap_pickercard(FluxSnapCtx const *ctx);
void                            flux_snap_pipspager(FluxSnapCtx const *ctx);
void                            flux_snap_progress(FluxSnapCtx const *ctx);
void                            flux_snap_progressring(FluxSnapCtx const *ctx);
void                            flux_snap_rating(FluxSnapCtx const *ctx);
void                            flux_snap_refresh(FluxSnapCtx const *ctx);
void                            flux_snap_repeatbutton(FluxSnapCtx const *ctx);
void                            flux_snap_scroll(FluxSnapCtx const *ctx);
void                            flux_snap_scrollbar(FluxSnapCtx const *ctx);
void                            flux_snap_selectoritem(FluxSnapCtx const *ctx);
void                            flux_snap_segmented(FluxSnapCtx const *ctx);
void                            flux_snap_segitem(FluxSnapCtx const *ctx);
void                            flux_snap_settingscard(FluxSnapCtx const *ctx);
void                            flux_snap_settingspart(FluxSnapCtx const *ctx);
void                            flux_snap_slider(FluxSnapCtx const *ctx);
void                            flux_snap_splitpane(FluxSnapCtx const *ctx);
void                            flux_snap_splitbody(FluxSnapCtx const *ctx);
void                            flux_snap_switch(FluxSnapCtx const *ctx);
void                            flux_snap_tabviewitem(FluxSnapCtx const *ctx);
void                            flux_snap_text(FluxSnapCtx const *ctx);
void                            flux_snap_fonticon(FluxSnapCtx const *ctx);
void                            flux_snap_textbox(FluxSnapCtx const *ctx);
void                            flux_snap_titlebar(FluxSnapCtx const *ctx);
void                            flux_snap_treeitem(FluxSnapCtx const *ctx);

void                            flux_snap_colitem(FluxSnapCtx const *ctx);
void                            flux_snap_colbutton(FluxSnapCtx const *ctx);
void                            flux_snap_list(FluxSnapCtx const *ctx);
void                            flux_snap_colheader(FluxSnapCtx const *ctx);
void                            flux_snap_appbar(FluxSnapCtx const *ctx);
void                            flux_snap_cmdbar(FluxSnapCtx const *ctx);
void                            flux_snap_cmdmore(FluxSnapCtx const *ctx);
void                            flux_snap_canvas(FluxSnapCtx const *ctx);
void                            flux_snap_shape(FluxSnapCtx const *ctx);

typedef struct FluxRenderCtx    FluxRenderCtx;
typedef struct FluxControlState FluxControlState;

void     flux_snapshot_build(FluxRenderSnap *snap, XentCtx const *ctx, XentNodeId node, FluxNodeRec const *nd);
uint64_t flux_snap_hash(
  FluxRenderSnap const *snap, FluxControlState const *state, float w, float h, FluxRenderCtx const *rc,
  bool *out_dynamic
);

#endif
