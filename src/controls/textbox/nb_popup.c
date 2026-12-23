#include "tb_internal.h"
#include "tb_metrics.h"

#include "controls/behavior/flux_flyout_binding.h"
#include "controls/draw/flux_control_draw.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_basic.h"
#include "controls/state/flux_button_state.h"
#include "host/flux_prop_apply.h"
#include "popup/flux_popup_tree.h"

#include <fluxent/flux_app.h>
#include <fluxent/flux_popup.h>

#define NB_POP_INSET 7.0f
#define NB_POP_BTN   36.0f
#define NB_POP_GAP   4.0f
#define NB_POP_W     (NB_POP_INSET * 2.0f + NB_POP_BTN)
#define NB_POP_H     (NB_POP_INSET * 2.0f + NB_POP_BTN * 2.0f + NB_POP_GAP)
#define NB_POP_DX    21.0f
#define NB_POP_DY    27.0f

static void nb_pop_step(FluxTextBoxInputState *tb, bool up) {
	if (!tb->base.enabled || !flux_nb_spinenabled(tb->nb, up)) return;
	flux_nb_step(tb, up ? tb->nb->small_change : -tb->nb->small_change);
	flux_nb_popupsync(tb);
}

static void       nb_pop_up(void *ctx) { nb_pop_step(( FluxTextBoxInputState * ) ctx, true); }

static void       nb_pop_down(void *ctx) { nb_pop_step(( FluxTextBoxInputState * ) ctx, false); }

static XentNodeId nb_pop_button(FluxTextBoxInputState *tb, char const *icon, void (*click)(void *), float y) {
	XentNodeId node = flux_repeat_init(&(FluxButtonDesc) {
	  .ctx = tb->ctx, .store = tb->store, .parent = tb->nb->pop_root, .on_click = click, .userdata = tb});
	if (node == XENT_NODE_INVALID) return node;
	flux_prop_repeaticon(tb->store, node, icon);
	flux_prop_repeatstyle(tb->store, node, FLUX_BUTTON_SUBTLE);
	FluxNodeRec *nd = flux_store_find(tb->store, node);
	if (nd && nd->component_data) {
		FluxRepeatButtonState *rb = ( FluxRepeatButtonState * ) nd->component_data;
		rb->font_size             = 16.0f;
		rb->text_control_button   = true;
	}
	xent_setfocusable(tb->ctx, node, false);
	xent_setpos(tb->ctx, node, (XentPoint) {NB_POP_INSET, y});
	xent_setsize(tb->ctx, node, (XentSize) {NB_POP_BTN, NB_POP_BTN});
	return node;
}

static bool nb_pop_build(FluxTextBoxInputState *tb) {
	FluxNBExt *nb = tb->nb;
	nb->pop_root  = flux_factory_createnode(tb->ctx, tb->store, XENT_NODE_INVALID, FLUX_CONTROL_FLYOUT);
	if (nb->pop_root == XENT_NODE_INVALID) return false;
	xent_setproto(tb->ctx, nb->pop_root, XENT_PROTOCOL_ABSOLUTE);
	xent_setsize(tb->ctx, nb->pop_root, (XentSize) {NB_POP_W, NB_POP_H});
	FluxNodeRec *root = flux_store_find(tb->store, nb->pop_root);
	if (root) root->focus_passive = true;
	nb->pop_up   = nb_pop_button(tb, "ChevronUp", nb_pop_up, NB_POP_INSET);
	nb->pop_down = nb_pop_button(tb, "ChevronDown", nb_pop_down, NB_POP_INSET + NB_POP_BTN + NB_POP_GAP);
	if (nb->pop_up == XENT_NODE_INVALID || nb->pop_down == XENT_NODE_INVALID) return false;
	nb->popup = flux_popup_create(flux_app_window(tb->app));
	if (!nb->popup) return false;
	flux_popup_setanim(nb->popup, FLUX_POPUP_ANIM_NONE);
	flux_popup_setshadow(nb->popup, true, FLUX_FLYOUT_CORNER);
	flux_popup_setdismissoutside(nb->popup, false);
	flux_popup_setsize(nb->popup, NB_POP_W, NB_POP_H);
	return flux_popup_setcontent(nb->popup, tb->ctx, tb->store, nb->pop_root)
	    && flux_popup_sethost(nb->popup, flux_app_input(tb->app), tb->node);
}

static bool nb_pop_wanted(FluxTextBoxInputState *tb) {
	FluxNodeRec *nd = flux_store_find(tb->store, tb->node);
	return tb->nb
	    && tb->app
	    && tb->nb->spin_placement == FLUX_NB_SPIN_COMPACT
	    && tb->base.enabled
	    && nd
	    && nd->state.focused;
}

static FluxRect nb_pop_anchor(FluxTextBoxInputState *tb) {
	FluxWindow *window = flux_app_window(tb->app);
	FluxRect    box    = flux_binding_screenanchor(window, tb->ctx, tb->store, tb->node);
	float       scale  = flux_window_dpi(window).dpi_x / FLUX_DPI_BASE;
	bool        rtl    = xent_resolved_dir(tb->ctx, tb->node) == XENT_DIRECTION_RTL;
	float       x      = rtl ? box.x + (NB_POP_DX - NB_POP_W) * scale : box.x + box.w - NB_POP_DX * scale;
	return (FluxRect) {x, box.y - NB_POP_DY * scale, 0.0f, 0.0f};
}

float flux_nb_trailingw(FluxNBExt const *nb) {
	if (!nb) return 0.0f;
	if (nb->spin_placement == FLUX_NB_SPIN_INLINE) return FLUX_NUMBER_BOX_SPIN_W;
	return nb->spin_placement == FLUX_NB_SPIN_COMPACT ? FLUX_NUMBER_BOX_POPUP_IND_W : 0.0f;
}

void flux_nb_popupsync(FluxTextBoxInputState *tb) {
	if (!nb_pop_wanted(tb)) {
		if (tb->nb && tb->nb->popup) flux_popup_dismiss(tb->nb->popup);
		return;
	}
	if (!tb->nb->popup && !nb_pop_build(tb)) return;
	flux_prop_repeatenabled(tb->store, tb->nb->pop_up, flux_nb_spinenabled(tb->nb, true));
	flux_prop_repeatenabled(tb->store, tb->nb->pop_down, flux_nb_spinenabled(tb->nb, false));
	if (flux_popup_visible(tb->nb->popup)) return;
	flux_popup_setrtl(tb->nb->popup, xent_resolved_dir(tb->ctx, tb->node) == XENT_DIRECTION_RTL);
	flux_popup_show(tb->nb->popup, nb_pop_anchor(tb), FLUX_PLACEMENT_BOTTOM);
}

void flux_nb_popupfree(FluxTextBoxInputState *tb) {
	if (!tb->nb) return;
	flux_popup_destroy(tb->nb->popup);
	tb->nb->popup = NULL;
	if (tb->nb->pop_root != XENT_NODE_INVALID) xent_node_destroy(tb->ctx, tb->nb->pop_root);
	tb->nb->pop_root = XENT_NODE_INVALID;
}
