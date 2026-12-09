#ifndef FLUX_COMPOSE_EFFECT_H
#define FLUX_COMPOSE_EFFECT_H

#include "compose/flux_compose.h"

WUC_Brush *flux_effect_backdropblur(FluxCompositor *c, float blur_amount);

WUC_Brush *flux_effect_hostblur(FluxCompositor *c, float blur_amount);

#endif
