#ifndef FLUX_RENDER_DL_REPLAY_H
#define FLUX_RENDER_DL_REPLAY_H

#include <stdbool.h>
#include <xtk/xtk_backend.h>
#include <xent/xent_display.h>

typedef struct FluxBackendCtx    FluxBackendCtx;
typedef struct FluxRenderCtx     FluxRenderCtx;
typedef struct ID2D1Geometry     ID2D1Geometry;
typedef struct ID2D1RenderTarget ID2D1RenderTarget;

XtkBackend                      *flux_xtk_backendcreate(FluxBackendCtx *bctx, XtkHost *host);
FluxBackendCtx                  *flux_xtk_backendctx(XtkBackend *backend);
void                             flux_xtk_backenddestroy(XtkBackend *backend);
void                             flux_xtk_setrc(XtkBackend *backend, FluxRenderCtx const *rc);

bool                             flux_xtk_replayrc(FluxRenderCtx const *rc, XentDl const *list);
/** Pushes a layer clipped to a rounded rectangle; the returned mask is borrowed. NULL pushes nothing. */
ID2D1Geometry                   *flux_dl_pushround(ID2D1RenderTarget *target, XentRect rect, float radius);

#endif
