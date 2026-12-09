#ifndef FLUX_GRAPHICS_COMPOSE_H
#define FLUX_GRAPHICS_COMPOSE_H

#include "fluxent/flux_gfx.h"
#include "compose/flux_compose.h"

#include <stdbool.h>

void                           flux_gfx_setopacity(FluxGfx *gfx, float opacity);
void                           flux_gfx_setplate(FluxGfx *gfx, float x, float y, float w, float h, float radius);

bool                           flux_graphics_compositionenabled(FluxGfx const *gfx);

FluxCompositor                *flux_graphics_compositor(FluxGfx *gfx);

WUC_Visual                    *flux_graphics_compositionroot(FluxGfx *gfx);

WUC_CompositionGraphicsDevice *flux_graphics_graphicsdevice(FluxGfx *gfx);

bool                           flux_gfx_enableacrylic(FluxGfx *gfx, float blur);
uint32_t                       flux_gfx_generation(FluxGfx const *gfx);
bool                           flux_gfx_haspresented(FluxGfx const *gfx);
void                           flux_gfx_presentdirty(FluxGfx *gfx, bool vsync, RECT const *dirty_px);

#endif
