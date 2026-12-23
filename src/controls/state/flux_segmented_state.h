#ifndef FLUX_SEGMENTED_STATE_H
#define FLUX_SEGMENTED_STATE_H

#include <fluxent/flux_types.h>
#include <xtk/xtk_types.h>

#include <stdbool.h>
#include <stdint.h>
#include <xent/xent.h>

typedef struct FluxStore          FluxStore;
typedef struct FluxInput          FluxInput;
typedef struct FluxWindow         FluxWindow;
typedef struct FluxSegmentedState FluxSegmentedState;

typedef struct FluxSegmentedItemState {
	FluxSegmentedState *owner;
	XentNodeId          node;
	int                 index;
	char const         *text;
	char const         *icon;
	float               text_w;
	float               text_h;
	bool                disabled;
	bool                selected;
} FluxSegmentedItemState;

struct FluxSegmentedState {
	XentCtx                 *ctx;
	FluxStore               *store;
	FluxInput               *input;
	FluxWindow              *window;
	XentNodeId               root;

	int                      count;
	int                      focused;
	int                      anchor;
	FluxSegmentedItemState **items;
	XtkSelRange             *ranges;

	XtkListSelMode           sel_mode;
	XtkSegmentedStyle        style;
	bool                     vertical;
	bool                     disabled;
};

typedef enum FluxSegmentedLayout
{
	FLUX_SEGMENTED_ROW,
	FLUX_SEGMENTED_STACK,
	FLUX_SEGMENTED_ICON_TOP,
} FluxSegmentedLayout;

static FluxSegmentedLayout inline flux_segmented_layout(FluxSegmentedItemState const *it) {
	if (!it->icon || !it->icon [0] || !it->text || !it->text [0] || it->owner->style == XTK_SEGMENTED_BUTTON)
		return FLUX_SEGMENTED_ROW;
	if (it->owner->style == XTK_SEGMENTED_PIVOT) return FLUX_SEGMENTED_STACK;
	return it->owner->vertical ? FLUX_SEGMENTED_ICON_TOP : FLUX_SEGMENTED_ROW;
}

#endif
