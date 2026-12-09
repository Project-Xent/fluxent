#ifndef FLUX_FLYOUT_BINDING_H
#define FLUX_FLYOUT_BINDING_H

#include "fluxent/flux_node_store.h"
#include "fluxent/flux_popup.h"

typedef struct FluxFlyout FluxFlyout;
typedef struct FluxMenu   FluxMenu;
typedef struct FluxWindow FluxWindow;

typedef struct FluxFlyoutBind {
	FluxStore    *store;
	XentNodeId    id;
	FluxFlyout   *flyout;
	FluxPlacement placement;
	XentCtx      *xctx;
	FluxWindow   *window;
} FluxFlyoutBind;

typedef struct FluxCtxFlyoutBind {
	FluxStore  *store;
	XentNodeId  id;
	FluxMenu   *menu;
	XentCtx    *xctx;
	FluxWindow *window;
} FluxCtxFlyoutBind;

void     flux_split_retarget(FluxStore *store, XentNodeId id);

FluxRect flux_binding_windowrect(XentCtx *ctx, FluxStore *store, XentNodeId node);
FluxRect flux_binding_screenanchor(FluxWindow *window, XentCtx *ctx, FluxStore *store, XentNodeId node);
FluxRect flux_binding_screenpoint(
  FluxWindow *window, XentCtx *ctx, FluxStore *store, XentNodeId node, float local_x, float local_y
);

void flux_prop_splitmenuex(FluxCtxFlyoutBind const *info);
void flux_split_clearmenu(FluxStore *store, XentNodeId id, FluxMenu *menu);

void flux_prop_menuex(FluxCtxFlyoutBind const *info);

#endif
