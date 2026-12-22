#include "flux_dmanip_sync.h"
#include "store/flux_node_rec.h"
#include "controls/state/flux_component_state.h"
#include "fluxent/flux_input.h"

#include <windows.h>

typedef struct DManipSyncContext {
	FluxDManip *dmanip;
	XentCtx    *ctx;
	FluxStore  *store;
	float       scale;
} DManipSyncContext;

typedef struct DManipNodeState {
	XentNodeId node;
	FluxRect   viewport;
	float      child_ax;
	float      child_ay;
} DManipNodeState;

static void dmanip_on_update(void *ctx, float sx, float sy) {
	FluxScrollState *sd = ( FluxScrollState * ) ctx;
	if (!sd) return;
	if (sd->rtl) sx = -sx;
	bool changed = sd->scroll_x != sx || sd->scroll_y != sy;
	sd->scroll_x = sx;
	sd->scroll_y = sy;
	if (!changed) return;
	sd->user_moved     = 1;
	sd->settle_pending = 1;
	flux_scroll_offsetchanged(sd);
}

static FluxDManipViewport *ensure_scroll_viewport(FluxDManip *dmanip, FluxScrollState *sd) {
	if (sd->dmanip_viewport) return ( FluxDManipViewport * ) sd->dmanip_viewport;

	FluxDManipViewport *vp = NULL;
	if (FAILED(flux_dmanip_viewportcreate(dmanip, &vp))) return NULL;

	flux_dmanip_vponchange(vp, dmanip_on_update, sd);
	sd->dmanip_viewport = vp;
	return vp;
}

static void sync_scroll_viewport(DManipSyncContext const *sync, FluxScrollState *sd, FluxRect const *viewport) {
	FluxDManipViewport *vp = ensure_scroll_viewport(sync->dmanip, sd);
	if (!vp) return;

	flux_dmanip_vpsetdpi(vp, sync->scale);

	int px = ( int ) (viewport->x * sync->scale + 0.5f);
	int py = ( int ) (viewport->y * sync->scale + 0.5f);
	int pw = ( int ) (viewport->w * sync->scale + 0.5f);
	int ph = ( int ) (viewport->h * sync->scale + 0.5f);
	flux_dmanip_vpsetrect(vp, px, py, pw, ph);

	int cw = ( int ) (sd->content_w * sync->scale + 0.5f);
	int ch = ( int ) (sd->content_h * sync->scale + 0.5f);
	flux_dmanip_vpsetaxes(vp, cw > pw && !sd->h_locked, ch > ph && !sd->v_locked);
	if (cw < pw) cw = pw;
	if (ch < ph) ch = ph;
	flux_dmanip_vpsetcontent(vp, sd->rtl ? pw - cw : 0, cw, ch);
	flux_dmanip_vpsetsnapy(vp, sd->snap_y * sync->scale);

	flux_dmanip_vpsync(vp, sd->rtl ? -sd->scroll_x : sd->scroll_x, sd->scroll_y);
}

static void sync_scroll_node(DManipSyncContext const *sync, DManipNodeState *state) {
	if (flux_node_type(sync->store, state->node) != FLUX_CONTROL_SCROLL) return;

	FluxNodeRec     *nd = flux_store_find(sync->store, state->node);
	FluxScrollState *sd = nd ? ( FluxScrollState * ) nd->component_data : NULL;
	if (!sd) return;

	sync_scroll_viewport(sync, sd, &state->viewport);
	state->child_ax -= flux_scroll_offx(sd);
	state->child_ay -= flux_scroll_offy(sd);
}

static void sync_node(DManipSyncContext const *sync, XentNodeId node, float ax_dip, float ay_dip) {
	if (node == XENT_NODE_INVALID) return;

	XentRect lr = {0};
	xent_layout_rect(sync->ctx, node, &lr);
	DManipNodeState state = {
	  .node     = node,
	  .viewport = {ax_dip + lr.x, ay_dip + lr.y, lr.w, lr.h},
	  .child_ax = ax_dip + lr.x,
	  .child_ay = ay_dip + lr.y,
	};

	sync_scroll_node(sync, &state);

	for (XentNodeId c = xent_node_first(sync->ctx, node); c != XENT_NODE_INVALID; c = xent_node_next(sync->ctx, c))
		if (!xent_collapsed(sync->ctx, c)) sync_node(sync, c, state.child_ax, state.child_ay);
}

void flux_dmanip_synctree(FluxDManip *dmanip, XentCtx *ctx, FluxStore *store, XentNodeId root, float scale) {
	if (!dmanip || !ctx || !store || root == XENT_NODE_INVALID) return;
	DManipSyncContext sync = {dmanip, ctx, store, scale};
	sync_node(&sync, root, 0.0f, 0.0f);
}

static bool dmanip_contact_one(FluxStore *store, XentNodeId node, uint32_t pointer_id) {
	FluxNodeRec        *nd = flux_store_find(store, node);
	FluxScrollState    *sd = nd && nd->component_type == FLUX_CONTROL_SCROLL ? nd->component_data : NULL;
	FluxDManipViewport *vp = sd ? ( FluxDManipViewport * ) sd->dmanip_viewport : NULL;
	if (!vp) return false;
	flux_dmanip_vpsync(vp, sd->rtl ? -sd->scroll_x : sd->scroll_x, sd->scroll_y);
	return SUCCEEDED(flux_dmanip_vpsetcontact(vp, pointer_id));
}

bool flux_dmanip_contact(FluxStore *store, XentNodeId node, uint32_t pointer_id) {
	XentCtx *ctx = flux_store_ctx(store);
	bool     any = false;
	for (; ctx && node != XENT_NODE_INVALID; node = xent_node_parent(ctx, node))
		any |= dmanip_contact_one(store, node, pointer_id);
	return any;
}

bool flux_dmanip_panhandoff(FluxDManip *dmanip, FluxInput *input, FluxStore *store, uint32_t pointer_id) {
	if (!dmanip || !input || !store || pointer_id == 0) return false;
	if (!flux_input_takepan(input)) return false;
	if (!flux_dmanip_contact(store, flux_input_pantarget(input), pointer_id)) return false;
	flux_input_clearpan(input);
	return true;
}

static void cleanup_scroll_node(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	if (flux_node_type(store, node) != FLUX_CONTROL_SCROLL) return;

	FluxNodeRec     *nd = flux_store_find(store, node);
	FluxScrollState *sd = nd ? ( FluxScrollState * ) nd->component_data : NULL;
	if (!sd || !sd->dmanip_viewport) return;

	flux_dmanip_viewportdestroy(( FluxDManipViewport * ) sd->dmanip_viewport);
	sd->dmanip_viewport = NULL;
}

static void cleanup_node(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	if (node == XENT_NODE_INVALID) return;

	cleanup_scroll_node(ctx, store, node);

	XentNodeId c = xent_node_first(ctx, node);
	while (c != XENT_NODE_INVALID) {
		cleanup_node(ctx, store, c);
		c = xent_node_next(ctx, c);
	}
}

void flux_dmanip_cleanuptree(XentCtx *ctx, FluxStore *store, XentNodeId root) {
	if (!ctx || !store || root == XENT_NODE_INVALID) return;
	cleanup_node(ctx, store, root);
}

void flux_dmanip_vprelease(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_SCROLL || !nd->component_data) return;

	FluxScrollState *sd = ( FluxScrollState * ) nd->component_data;
	if (!sd->dmanip_viewport) return;
	flux_dmanip_viewportdestroy(( FluxDManipViewport * ) sd->dmanip_viewport);
	sd->dmanip_viewport = NULL;
}
