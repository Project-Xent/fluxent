#ifndef FLUX_POPUP_TREE_H
#define FLUX_POPUP_TREE_H

#include <fluxent/flux_popup.h>
#include "render/flux_render_internal.h"

typedef struct FluxPopupTree  FluxPopupTree;
typedef struct FluxUiaContext FluxUiaContext;
typedef LRESULT               (*FluxPopupObjectFn)(void *ctx, HWND hwnd, WPARAM wp, LPARAM lp);
typedef bool                  (*FluxPopupOwnerPressFn)(void *ctx, XentNodeId node);

FluxPopupTree                *flux_popup_treecreate(FluxWindow *owner, XentCtx *ctx, FluxStore *store, XentNodeId root);
void                          flux_popup_treedestroy(FluxPopupTree *tree);
bool flux_popup_treepaint(FluxPopupTree *tree, FluxPopup *popup, FluxRenderCtx const *surface, double *out_next_redraw);
bool flux_popup_commandbaraccessscope(HWND owner, FluxUiaContext *info);
bool flux_popup_sethost(FluxPopup *popup, FluxInput *input, XentNodeId owner);
void flux_popup_rebind(FluxPopup *popup, XentNodeId owner);
void flux_popup_onownerpress(FluxPopup *popup, FluxPopupOwnerPressFn cb, void *ctx);
bool flux_popup_ownerpresspasses(HWND owner, XentNodeId node);
float flux_popup_fitcontentheight(FluxPopup const *popup, float height);
void  flux_popup_setscale(FluxPopup *popup, float sx, float sy, float cx, float cy);
void  flux_popup_onobject(FluxPopup *popup, FluxPopupObjectFn cb, void *ctx);

#endif
