#ifndef FLUX_COMPOSE_RENDER_H
#define FLUX_COMPOSE_RENDER_H

#include "compose/flux_compose.h"
#include "fluxent/flux_node_store.h"

typedef struct FluxRenderCtx     FluxRenderCtx;
typedef struct FluxEngine        FluxEngine;
typedef struct FluxThemeRipple   FluxThemeRipple;

typedef struct FluxComposeRender FluxComposeRender;

FluxComposeRender *
flux_compose_rendercreate(FluxCompositor *c, WUC_CompositionGraphicsDevice *gdev, WUC_Visual *root, FluxEngine *engine);

void flux_compose_renderdestroy(FluxComposeRender *r);

void flux_compose_renderframe(
  FluxComposeRender *r, XentCtx *ctx, FluxStore *store, XentNodeId root, FluxRenderCtx const *rc_tmpl, FluxColor clear,
  FluxThemeRipple *ripple
);

bool flux_compose_redirectscroll(FluxComposeRender *r, XentNodeId node, uint32_t pointer_id);

#endif
