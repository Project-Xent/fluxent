#ifndef FLUX_TEACHTIP_INTERNAL_H
#define FLUX_TEACHTIP_INTERNAL_H

#include "controls/state/flux_teaching_tip_state.h"

#include <xent/xent_display.h>

#include <stdbool.h>
#include <stdint.h>

#define FLUX_TIP_TAIL_EDGE_NONE   0
#define FLUX_TIP_TAIL_EDGE_TOP    1
#define FLUX_TIP_TAIL_EDGE_BOTTOM 2
#define FLUX_TIP_TAIL_EDGE_LEFT   3
#define FLUX_TIP_TAIL_EDGE_RIGHT  4

typedef struct FluxRenderCtx FluxRenderCtx;
typedef struct FluxText      FluxText;

typedef struct FluxTeachTipPaint {
	FluxTeachingTipState const *model;
	float                       tip_w, tip_h;
	uint8_t                     tail_edge;
	float                       tail_center;
	FluxColor                   background;
} FluxTeachTipPaint;

XentDl *flux_teachtip_recordsurface(FluxRenderCtx const *rc, FluxTeachTipPaint const *info);

float   flux_teachtip_textheight(FluxText *text, char const *s, bool title, float max_w);

#endif
