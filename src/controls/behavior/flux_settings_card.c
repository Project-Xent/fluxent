#include "controls/flux_control_uia.h"
#include "a11y/flux_uia_ids.h"
#include "controls/behavior/flux_expander_internal.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_container.h"
#include "controls/flux_module.h"
#include "controls/state/flux_checkbox_state.h"
#include "controls/state/flux_settings_state.h"
#include "fluxent/flux_input.h"
#include "fluxent/flux_window.h"
#include "host/flux_host_content.h"
#include "render/flux_icon.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define SET_PAD         16.0f
#define SET_ICON        20.0f
#define SET_ICON_LEAD   2.0f
#define SET_ICON_TRAIL  20.0f
#define SET_ACTION      13.0f
#define SET_ACTION_LEAD 14.0f
#define SET_PANEL_TRAIL 24.0f
#define SET_ROW_GAP     8.0f
#define SET_WRAP        476.0f
#define SET_WRAP_NOICON 286.0f
#define SET_CONTENT_MIN 120.0f
#define SET_ACTION_ICON "\xEE\xA5\xB4"

static char const *settings_text(FluxSettingsBody const *body, FluxSettingsPartKind kind) {
	FluxNodeRec const      *nd   = flux_store_find(body->store, body->parts [kind]);
	FluxSettingsPart const *part = nd ? ( FluxSettingsPart const * ) nd->component_data : NULL;
	return part && part->text && part->text [0] ? part->text : NULL;
}

static void settings_part_destroy(void *component_data) {
	FluxSettingsPart *part = ( FluxSettingsPart * ) component_data;
	if (part) flux_str_free(part->text);
	free(part);
}

static void settings_part_name(FluxStore *store, XentNodeId node, char *out, size_t size) {
	FluxNodeRec const      *nd   = flux_store_find(store, node);
	FluxSettingsPart const *part = nd ? ( FluxSettingsPart const * ) nd->component_data : NULL;
	snprintf(out, size, "%s", part && part->text ? part->text : "");
}

static FluxUiaHooks const uia_settings_button
  = {.role = FLUX_UIA_BUTTON, .patterns = FLUX_UIA_P_INVOKE, .invoked = true, .name = flux_settings_uianame};
static FluxUiaHooks const uia_settings_text = {.role = FLUX_UIA_TEXT, .name = settings_part_name};

static bool               settings_part_create(FluxSettingsBody *body, FluxSettingsPartKind kind, XentNodeId parent) {
	XentNodeId        node = flux_factory_createnode(body->ctx, body->store, parent, FLUX_CONTROL_SETTINGS_PART);
	FluxNodeRec      *nd   = node != XENT_NODE_INVALID ? flux_store_find(body->store, node) : NULL;
	FluxSettingsPart *part = nd ? ( FluxSettingsPart * ) calloc(1, sizeof(*part)) : NULL;
	if (!part) return false;
	part->body                 = body;
	part->kind                 = kind;
	nd->component_data         = part;
	nd->destroy_component_data = settings_part_destroy;
	body->parts [kind]         = node;
	xent_setcollapsed(body->ctx, node, true);
	if (kind == FLUX_SETTINGS_TITLE || kind == FLUX_SETTINGS_DESCRIPTION) {
		nd->uia = &uia_settings_text;
		xent_setfontsize(body->ctx, node, kind == FLUX_SETTINGS_TITLE ? 14.0f : 12.0f);
		xent_setlinebreak(body->ctx, node, XENT_LINEBREAK_WORDWRAP);
		return true;
	}
	bool  icon = kind == FLUX_SETTINGS_ICON;
	float side = icon ? SET_ICON : SET_ACTION;
	xent_setsize(body->ctx, node, (XentSize) {side, side});
	xent_setshrink(body->ctx, node, 0.0f);
	xent_setm(
	  body->ctx, node,
	  icon ? (XentInsets) {SET_ICON_LEAD, 0.0f, SET_ICON_TRAIL, 0.0f} : (XentInsets) {SET_ACTION_LEAD, 0.0f, 0.0f, 0.0f}
	);
	return true;
}

static XentNodeId settings_box(FluxSettingsBody *body, XentNodeId parent, XentFlexDirection dir, XentFlexAlign items) {
	XentNodeId node = flux_factory_createnode(body->ctx, body->store, parent, FLUX_CONTROL_CONTAINER);
	if (node == XENT_NODE_INVALID) return node;
	xent_setproto(body->ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(body->ctx, node, dir);
	xent_setitems(body->ctx, node, items);
	xent_setfit(body->ctx, node, false, true);
	return node;
}

static void settings_fill(FluxSettingsBody const *body, XentNodeId node, bool fill) {
	xent_setgrow(body->ctx, node, fill ? 1.0f : 0.0f);
	xent_setbasis(body->ctx, node, fill ? 0.0f : NAN);
}

bool flux_settings_init(FluxSettingsBody *body) {
	body->main        = settings_box(body, body->owner, XENT_FLEX_ROW, XENT_FLEX_ALIGN_CENTER);
	body->top         = settings_box(body, body->main, XENT_FLEX_ROW, XENT_FLEX_ALIGN_CENTER);
	bool icon         = settings_part_create(body, FLUX_SETTINGS_ICON, body->top);
	body->panel       = settings_box(body, body->top, XENT_FLEX_COLUMN, XENT_FLEX_ALIGN_STRETCH);
	bool title        = settings_part_create(body, FLUX_SETTINGS_TITLE, body->panel);
	bool subtitle     = settings_part_create(body, FLUX_SETTINGS_DESCRIPTION, body->panel);
	body->description = settings_box(body, body->panel, XENT_FLEX_COLUMN, XENT_FLEX_ALIGN_START);
	body->content     = settings_box(body, body->main, XENT_FLEX_COLUMN, XENT_FLEX_ALIGN_END);
	bool action       = settings_part_create(body, FLUX_SETTINGS_ACTION, body->owner);
	if (!icon || !title || !subtitle || !action || body->content == XENT_NODE_INVALID) return false;
	body->width = NAN;
	settings_fill(body, body->main, true);
	settings_fill(body, body->panel, true);
	xent_setshrink(body->ctx, body->content, 0.0f);
	xent_setproto(body->ctx, body->owner, XENT_PROTOCOL_FLEX);
	xent_setflexdir(body->ctx, body->owner, XENT_FLEX_ROW);
	xent_setitems(body->ctx, body->owner, XENT_FLEX_ALIGN_CENTER);
	flux_settings_settext(body, FLUX_SETTINGS_ACTION, SET_ACTION_ICON);
	return true;
}

void        flux_settings_release(FluxSettingsBody *body) { flux_str_free(body->action_tip); }

static void settings_layout(FluxSettingsBody *body) {
	XentCtx *ctx        = body->ctx;
	float    wrap_at    = body->wrap_width > 0.0f ? body->wrap_width : SET_WRAP;
	float    no_icon_at = body->no_icon_width > 0.0f ? body->no_icon_width : SET_WRAP_NOICON;
	float    width      = body->width - body->trailing;
	bool     left       = body->align == XTK_SETTINGS_ALIGN_LEFT;
	bool     wrapped    = body->align == XTK_SETTINGS_ALIGN_RIGHT && width < wrap_at;
	bool     stacked    = wrapped || body->align != XTK_SETTINGS_ALIGN_RIGHT;
	bool     title      = !left && settings_text(body, FLUX_SETTINGS_TITLE);
	bool     subtitle   = !left && !body->has_description && settings_text(body, FLUX_SETTINGS_DESCRIPTION);
	bool     icon       = !left && !(wrapped && width < no_icon_at) && settings_text(body, FLUX_SETTINGS_ICON);
	bool     header     = title || subtitle || (!left && body->has_description);
	float    lead       = stacked && icon ? SET_ICON_LEAD + SET_ICON + SET_ICON_TRAIL : 0.0f;

	xent_setcollapsed(ctx, body->parts [FLUX_SETTINGS_ICON], !icon);
	xent_setcollapsed(ctx, body->parts [FLUX_SETTINGS_TITLE], !title);
	xent_setcollapsed(ctx, body->parts [FLUX_SETTINGS_DESCRIPTION], !subtitle);
	xent_setcollapsed(ctx, body->description, left || !body->has_description);
	xent_setcollapsed(
	  ctx, body->parts [FLUX_SETTINGS_ACTION], !body->clickable || body->hide_action || body->trailing > 0.0f
	);
	xent_setcollapsed(ctx, body->content, !body->has_content);
	xent_setcollapsed(ctx, body->top, stacked && !header && !icon);

	xent_setflexdir(ctx, body->main, stacked ? XENT_FLEX_COLUMN : XENT_FLEX_ROW);
	xent_setitems(ctx, body->main, stacked ? XENT_FLEX_ALIGN_STRETCH : XENT_FLEX_ALIGN_CENTER);
	xent_setgap(ctx, body->main, stacked && !left && header && body->has_content ? SET_ROW_GAP : 0.0f);
	settings_fill(body, body->top, !stacked);
	xent_setm(ctx, body->panel, (XentInsets) {0.0f, 0.0f, wrapped ? 0.0f : SET_PANEL_TRAIL, 0.0f});
	xent_setm(ctx, body->content, (XentInsets) {lead, 0.0f, 0.0f, 0.0f});
	xent_setitems(ctx, body->content, wrapped || left ? XENT_FLEX_ALIGN_START : XENT_FLEX_ALIGN_END);
	xent_setfit(ctx, body->content, !stacked, true);
}

static bool settings_adopt(FluxSettingsBody const *body, XentNodeId parent) {
	bool changed = false;
	for (XentNodeId child = xent_node_first(body->ctx, parent); child != XENT_NODE_INVALID;
	  child               = xent_node_next(body->ctx, child))
	{
		FluxNodeRec    *nd   = flux_store_find(body->store, child);
		FluxControlType type = nd ? nd->component_type : FLUX_CONTROL_CONTAINER;
		if (type == FLUX_CONTROL_CONTAINER || type == FLUX_CONTROL_NAV_SLOT) {
			changed |= settings_adopt(body, child);
			continue;
		}
		if (type == FLUX_CONTROL_SWITCH) {
			FluxCheckboxState *cd = ( FluxCheckboxState * ) nd->component_data;
			if (!cd || cd->trailing) continue;
			cd->trailing = true;
			flux_switch_updatemetrics(body->store, child);
			changed = true;
			continue;
		}
		if (type != FLUX_CONTROL_SLIDER && type != FLUX_CONTROL_COMBO_BOX && type != FLUX_CONTROL_TEXT_INPUT) continue;
		XentSize least = xent_minsize(body->ctx, child);
		if (least.w >= SET_CONTENT_MIN) continue;
		xent_setminsize(body->ctx, child, (XentSize) {SET_CONTENT_MIN, least.h});
		changed = true;
	}
	return changed;
}

bool flux_settings_sync(FluxSettingsBody *body, float width) {
	bool content     = xent_node_first(body->ctx, body->content) != XENT_NODE_INVALID;
	bool description = xent_node_first(body->ctx, body->description) != XENT_NODE_INVALID;
	bool changed     = content && settings_adopt(body, body->content);
	if (body->disabled) changed |= flux_host_enablecontent(body->store, body->content, false);
	if (width == body->width && content == body->has_content && description == body->has_description) return changed;
	body->width           = width;
	body->has_content     = content;
	body->has_description = description;
	settings_layout(body);
	return true;
}

void flux_settings_settext(FluxSettingsBody *body, FluxSettingsPartKind kind, char const *text) {
	XentNodeId        node = body->parts [kind];
	FluxNodeRec      *nd   = flux_store_find(body->store, node);
	FluxSettingsPart *part = nd ? ( FluxSettingsPart * ) nd->component_data : NULL;
	if (!part) return;
	flux_str_replace(&part->text, text);
	if (kind == FLUX_SETTINGS_TITLE || kind == FLUX_SETTINGS_DESCRIPTION) xent_settext(body->ctx, node, text);
	settings_layout(body);
	if (body->window) flux_window_redraw(body->window);
}

void flux_settings_setenabled(FluxSettingsBody *body, bool enabled) {
	if (body->disabled == !enabled) return;
	body->disabled = !enabled;
	xent_sem_setenabled(body->ctx, body->owner, enabled);
	flux_host_enablecontent(body->store, body->content, enabled);
	if (body->window) flux_window_redraw(body->window);
}

FluxSettingsLook flux_settings_look(FluxSettingsBody const *body) {
	FluxSettingsLook   look = {.enabled = !body->disabled};
	FluxNodeRec const *nd   = flux_store_find(body->store, body->owner);
	if (!look.enabled || !nd || !body->clickable) return look;
	look.pressed    = nd->state.pressed;
	XentNodeId over = flux_input_hover(body->input);
	while (over != XENT_NODE_INVALID && over != body->owner) over = xent_node_parent(body->ctx, over);
	look.hovered = look.pressed || (over != XENT_NODE_INVALID);
	return look;
}

static FluxSettingsBody *card_body(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_SETTINGS_CARD) return NULL;
	return ( FluxSettingsBody * ) nd->component_data;
}

static void card_destroy(void *component_data) {
	if (!component_data) return;
	flux_settings_release(( FluxSettingsBody * ) component_data);
	free(component_data);
}

static char const *card_tooltip(void *ctx, float x, float y) {
	FluxSettingsBody const *body = ( FluxSettingsBody const * ) ctx;
	XentRect                card = {0}, icon = {0};
	XentNodeId              part = body->parts [FLUX_SETTINGS_ACTION];
	if (!body->action_tip || !body->action_tip [0] || xent_collapsed(body->ctx, part)) return NULL;
	if (!xent_layout_rect(body->ctx, body->owner, &card) || !xent_layout_rect(body->ctx, part, &icon)) return NULL;
	float left = icon.x - card.x, top = icon.y - card.y;
	return x >= left && x < left + icon.w && y >= top && y < top + icon.h ? body->action_tip : NULL;
}

static void card_metrics(FluxSettingsBody *body) {
	XentInsets pad = {SET_PAD, SET_PAD, SET_PAD, SET_PAD};
	if (body->item) pad = (XentInsets) {58.0f, 8.0f, body->clickable ? 16.0f : 44.0f, 8.0f};
	xent_setp(body->ctx, body->owner, pad);
	xent_setminsize(body->ctx, body->owner, (XentSize) {148.0f, body->item ? 52.0f : 68.0f});
}

XentNodeId flux_settingscard_init(FluxSettingsCardDesc const *info) {
	XentNodeId        root = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_SETTINGS_CARD);
	FluxNodeRec      *nd   = root != XENT_NODE_INVALID ? flux_store_find(info->store, root) : NULL;
	FluxSettingsBody *body = nd ? ( FluxSettingsBody * ) calloc(1, sizeof(*body)) : NULL;
	if (!body) return root == XENT_NODE_INVALID ? root : flux_factory_failnode(info->ctx, info->store, root);
	body->ctx                   = info->ctx;
	body->store                 = info->store;
	body->input                 = info->input;
	body->window                = info->window;
	body->owner                 = root;
	nd->component_data          = body;
	nd->destroy_component_data  = card_destroy;
	nd->behavior.tooltip_at     = card_tooltip;
	nd->behavior.tooltip_at_ctx = body;
	if (!flux_settings_init(body)) return flux_factory_failnode(info->ctx, info->store, root);
	xent_setfit(info->ctx, root, false, true);
	xent_setshrink(info->ctx, root, 0.0f);
	xent_setfocusable(info->ctx, root, false);
	card_metrics(body);
	return root;
}

void flux_settingscard_retarget(FluxStore *store, XentNodeId node) {
	FluxSettingsBody *body = card_body(store, node);
	if (body) body->owner = node;
}

FluxSettingsBody *flux_settings_of(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd && nd->component_type == FLUX_CONTROL_SETTINGS_EXPANDER && nd->component_data)
		return (( FluxExpanderState * ) nd->component_data)->settings;
	return card_body(store, node);
}

void flux_settings_setpart(FluxStore *store, XentNodeId node, FluxSettingsPartKind kind, char const *text) {
	FluxSettingsBody *body = flux_settings_of(store, node);
	if (!body) return;
	flux_settings_settext(body, kind, kind == FLUX_SETTINGS_ACTION && (!text || !text [0]) ? SET_ACTION_ICON : text);
}

void flux_settings_enable(FluxStore *store, XentNodeId node, bool enabled) {
	FluxSettingsBody *body = flux_settings_of(store, node);
	if (!body) return;
	flux_settings_setenabled(body, enabled);
	if (body->owner != node) xent_sem_setenabled(body->ctx, node, enabled);
}

void flux_settings_setwrap(FluxStore *store, XentNodeId node, float width, bool no_icon) {
	FluxSettingsBody *body = flux_settings_of(store, node);
	if (!body) return;
	*(no_icon ? &body->no_icon_width : &body->wrap_width) = width;
	settings_layout(body);
}

void flux_settingscard_setclickable(FluxStore *store, XentNodeId node, bool clickable) {
	FluxSettingsBody *body = card_body(store, node);
	if (!body || body->clickable == clickable) return;
	body->clickable = clickable;
	xent_setfocusable(body->ctx, node, clickable);
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd) nd->uia = clickable ? &uia_settings_button : NULL;
	card_metrics(body);
	settings_layout(body);
}

void flux_settingscard_setaction(FluxStore *store, XentNodeId node, bool visible) {
	FluxSettingsBody *body = card_body(store, node);
	if (!body) return;
	body->hide_action = !visible;
	settings_layout(body);
}

void flux_settingscard_settip(FluxStore *store, XentNodeId node, char const *tip) {
	FluxSettingsBody *body = card_body(store, node);
	if (body) flux_str_replace(&body->action_tip, tip);
}

void flux_settingscard_setalign(FluxStore *store, XentNodeId node, XtkSettingsAlign align) {
	FluxSettingsBody *body = card_body(store, node);
	if (!body) return;
	body->align = align;
	settings_layout(body);
}

void flux_settingscard_placed(FluxStore *store, XentNodeId node) {
	FluxSettingsBody *body = card_body(store, node);
	if (!body) return;
	bool item = flux_expander_isitems(store, xent_node_parent(body->ctx, node));
	if (body->item == item) return;
	body->item = item;
	card_metrics(body);
}

bool flux_settings_edges(FluxSettingsBody const *body, bool *first, bool *last) {
	*first = *last = false;
	if (!body->item) return false;
	XentNodeId parent = xent_node_parent(body->ctx, body->owner);
	*first            = xent_node_prev(body->ctx, body->owner) == XENT_NODE_INVALID
	                 && flux_expander_bareedge(body->store, parent, false);
	*last             = xent_node_next(body->ctx, body->owner) == XENT_NODE_INVALID
	                 && flux_expander_bareedge(body->store, parent, true);
	return true;
}

XentNodeId flux_settings_slot(FluxStore *store, XentNodeId node, uint32_t slot) {
	FluxSettingsBody *body = flux_settings_of(store, node);
	if (!body) return XENT_NODE_INVALID;
	if (slot == XTK_SETTINGS_SLOT_DESCRIPTION) return body->description;
	if (body->owner == node || slot == XTK_SETTINGS_SLOT_HEADER_CONTENT) return body->content;
	return flux_expander_itemshost(store, node, slot);
}

void flux_settings_slotchanged(FluxStore *store, XentNodeId node) {
	XentCtx     *ctx = flux_store_ctx(store);
	FluxNodeRec *nd  = flux_store_find(store, node);
	XentNodeId   at  = nd ? xent_node_parent(ctx, node) : XENT_NODE_INVALID;
	XentNodeId   up  = at;
	while (up != XENT_NODE_INVALID && !flux_settings_of(store, up)) up = xent_node_parent(ctx, up);
	if (up == XENT_NODE_INVALID) return;
	XentNodeId host = flux_settings_slot(store, up, nd->nav_slot);
	if (host != at) xent_node_reparent(ctx, host, node, XENT_NODE_INVALID);
}

uint32_t flux_settingscard_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	XentRect          rect = {0};
	FluxSettingsBody *body = card_body(store, node);
	( void ) nd;
	if (!body || !xent_layout_rect(ctx, node, &rect)) return 0u;
	return flux_settings_sync(body, rect.w) ? FLUX_FRAME_REDRAW : 0u;
}

char const *flux_settings_header(FluxStore *store, XentNodeId node) {
	FluxSettingsBody const *body = flux_settings_of(store, node);
	return body ? settings_text(body, FLUX_SETTINGS_TITLE) : NULL;
}

void flux_settings_uianame(FluxStore *store, XentNodeId node, char *out, size_t size) {
	char const *header = flux_settings_header(store, node);
	snprintf(out, size, "%s", header ? header : "");
}

char const *flux_settings_uiacontent(FluxStore *store, XentNodeId node) {
	XentCtx   *ctx  = flux_store_ctx(store);
	XentNodeId host = xent_node_parent(ctx, node);
	if (flux_node_type(store, host) == FLUX_CONTROL_NAV_SLOT) host = xent_node_parent(ctx, host);
	XentNodeId up = host;
	for (int i = 0; i < 4 && up != XENT_NODE_INVALID && !flux_settings_of(store, up); i++)
		up = xent_node_parent(ctx, up);
	FluxSettingsBody const *body = flux_settings_of(store, up);
	return body && body->content == host ? settings_text(body, FLUX_SETTINGS_TITLE) : NULL;
}
