#ifndef FLUX_A11Y_UIA_H
#define FLUX_A11Y_UIA_H

#include "fluxent/flux_node_store.h"

#include <stdbool.h>
#include <windows.h>

typedef struct FluxText FluxText;

typedef struct FluxUiaContext {
	XentCtx   *ctx;
	XentNodeId root;
	HWND       hwnd;
	FluxStore *store;
	FluxText  *text;
} FluxUiaContext;

void                       *flux_uia_providercreate(FluxUiaContext const *info);

void                        flux_uia_raisefocus(FluxUiaContext const *info, XentNodeId node, int sub);
int                         flux_uia_focussub(FluxUiaContext const *info, XentNodeId node);

typedef struct FluxUiaTip   FluxUiaTip;
typedef struct FluxUiaWatch FluxUiaWatch;

FluxUiaWatch               *flux_uiawatch_create(void);
void                        flux_uiawatch_destroy(FluxUiaWatch *watch);
void                        flux_uiawatch_flush(FluxUiaContext const *info);
void                        flux_uiawatch_pump(FluxUiaWatch *watch, FluxUiaContext const *info);

FluxUiaTip                 *flux_uiatip_create(void);
void                        flux_uiatip_release(FluxUiaTip *tip);
void                        flux_uiatip_update(FluxUiaTip *tip, HWND hwnd, char const *text);
LRESULT                     flux_uiatip_object(void *ctx, HWND hwnd, WPARAM wp, LPARAM lp);
void                        flux_uiatip_raise(FluxUiaTip *tip, bool opened);

#endif
