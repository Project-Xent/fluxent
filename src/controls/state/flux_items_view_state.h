#ifndef FLUX_ITEMS_VIEW_DATA_H
#define FLUX_ITEMS_VIEW_DATA_H

#include "flux_list_view_state.h"

typedef struct FluxItemsViewState {
	FluxListViewState  list;
	XtkItemsViewLayout layout;
	float              item_spacing;
} FluxItemsViewState;

#endif
