#ifndef FLUX_DMANIP_H
#define FLUX_DMANIP_H

#include <windows.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct FluxDManip         FluxDManip;
typedef struct FluxDManipViewport FluxDManipViewport;

typedef void                      (*FluxDManipContentUpdatedFn)(void *ctx, float scroll_x, float scroll_y);

HRESULT                           flux_dmanip_create(HWND hwnd, FluxDManip **out);

void                              flux_dmanip_destroy(FluxDManip *dm);

bool                              flux_dmanip_tick(FluxDManip *dm);

HRESULT                           flux_dmanip_viewportcreate(FluxDManip *dm, FluxDManipViewport **out);

void                              flux_dmanip_viewportdestroy(FluxDManipViewport *vp);

void                              flux_dmanip_vpsetrect(FluxDManipViewport *vp, int x, int y, int w, int h);

void                              flux_dmanip_vpsetcontent(FluxDManipViewport *vp, int x, int w, int h);
void                              flux_dmanip_vpsetaxes(FluxDManipViewport *vp, bool x, bool y);

bool                              flux_dmanip_vpactive(FluxDManipViewport const *vp);

void                              flux_dmanip_vpsetdpi(FluxDManipViewport *vp, float scale);

void                              flux_dmanip_vpsetsnapy(FluxDManipViewport *vp, float interval);

HRESULT                           flux_dmanip_vpsetcontact(FluxDManipViewport *vp, uint32_t pointer_id);

void flux_dmanip_vponchange(FluxDManipViewport *vp, FluxDManipContentUpdatedFn cb, void *ctx);

/** `scroll_x` is physical: negative when RTL content sits left of the viewport. */
void flux_dmanip_vpsync(FluxDManipViewport *vp, float scroll_x, float scroll_y);

#endif
