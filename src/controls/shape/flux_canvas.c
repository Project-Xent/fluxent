#include "controls/shape/flux_shape_internal.h"
#include "controls/draw/flux_control_draw.h"
#include "host/flux_host_internal.h"
#include "render/flux_render_snap.h"
#include "store/flux_node_rec.h"

#include <stdlib.h>

static void canvas_destroy(void *component_data) {
	FluxCanvasState *cd = ( FluxCanvasState * ) component_data;
	if (!cd) return;
	xent_dl_free(cd->dl);
	free(cd);
}

bool flux_canvas_shell(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) ctx;
	( void ) env;
	FluxNodeRec *nd = flux_store_ensure(store, node);
	if (!nd) return false;
	FluxCanvasState *cd = ( FluxCanvasState * ) calloc(1, sizeof(*cd));
	if (!cd) return false;
	nd->component_data         = cd;
	nd->destroy_component_data = canvas_destroy;
	return true;
}

bool flux_canvas_setdl(FluxStore *store, XentNodeId node, void const *data, uint32_t len) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_CANVAS) return false;
	FluxCanvasState *cd = ( FluxCanvasState * ) nd->component_data;
	if (!cd) return false;
	XentDl *next = NULL;
	if (data && len > 0u) {
		next = xent_dl_decode(data, len);
		if (!next) return false;
	}
	xent_dl_free(cd->dl);
	cd->dl = next;
	cd->rev++;
	nd->dl_hash = 0u;
	return true;
}

void flux_snap_canvas(FluxSnapCtx const *ctx) {
	FluxCanvasState const *cd = ( FluxCanvasState const * ) ctx->data;
	ctx->snap->u.canvas.dl    = cd ? cd->dl : NULL;
	ctx->snap->u.canvas.rev   = cd ? cd->rev : 0u;
}

XentDl *flux_canvas_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *local_bounds, FluxControlState const *state
) {
	if (snap->u.canvas.dl) return xent_dl_clone(snap->u.canvas.dl);
	return flux_container_record(rc, snap, local_bounds, state);
}

static bool prop_canvas_dl(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	return flux_canvas_setdl(R->store, node, v->u.bytes.data, v->u.bytes.len);
}

FluxPropHandler const flux_props_canvas [] = {
  {XTK_PROP_CANVAS_DL, XTK_VALUE_BYTES, prop_canvas_dl},
  {0,                  XTK_VALUE_NONE,  NULL          },
};
