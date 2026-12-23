#ifndef FLUX_CHECKBOX_DATA_H
#define FLUX_CHECKBOX_DATA_H

#include <fluxent/flux_types.h>

#include <stdbool.h>

typedef enum FluxCheckState
{
	FLUX_CHECK_UNCHECKED,
	FLUX_CHECK_CHECKED,
	FLUX_CHECK_INDETERMINATE,
} FluxCheckState;

typedef struct FluxStore FluxStore;

typedef struct FluxCheckboxState {
	char const    *label;
	char const    *group_name;
	char const    *on_content;
	char const    *off_content;
	XentCtx       *ctx;
	FluxStore     *store;
	XentNodeId     node;
	FluxCheckState state;
	bool           is_three_state;
	bool           is_radio;
	bool           on_set;
	bool           off_set;
	bool           trailing;
	bool           dragging;
	bool           dragged;
	FluxPoint      drag_origin;
	float          drag_knob;
	void           (*on_change)(void *ctx, FluxCheckState new_state);
	void          *on_change_ctx;
} FluxCheckboxState;

char const *flux_switch_text(FluxCheckboxState const *cd, bool on);
bool        flux_radio_samegroup(FluxStore *store, XentNodeId a, XentNodeId b);
bool        flux_radio_grouped(FluxStore *store, XentNodeId id);

static void inline flux_checkbox_setstate(FluxCheckboxState *cd, FluxCheckState state) {
	cd->state = state;
	if (cd->ctx)
		xent_sem_setchecked(
		  cd->ctx, cd->node,
		  state == FLUX_CHECK_CHECKED         ? 1u
		  : state == FLUX_CHECK_INDETERMINATE ? 2u
		                                      : 0u
		);
}

#endif
