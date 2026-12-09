#ifndef FLUX_PICKER_INTERNAL_H
#define FLUX_PICKER_INTERNAL_H

#include "controls/behavior/flux_picker_flyout.h"
#include "controls/state/flux_picker_state.h"

struct FluxPickerOps {
	float       width;
	void        (*face)(FluxPickerState *pd);
	void        (*fill)(FluxPickerState *pd, FluxPickerFlyout *fly);
	void        (*load)(FluxPickerState *pd);
	void        (*select)(FluxPickerState *pd, int column, int index);
	int         (*accept)(FluxPickerState *pd);
	void        (*spoken)(FluxPickerState const *pd, char *out, size_t size);
	char const *kind;
};

bool flux_picker_setup(
  FluxPickerState *pd, XentCtx *ctx, FluxStore *store, XentNodeId root, FluxControlType type, float width
);

void flux_picker_refresh(FluxPickerState *pd);

void flux_picker_destroy(void *component_data);

void flux_picker_snapshot(FluxPickerSnap *out, FluxPickerState const *pd);

#endif
