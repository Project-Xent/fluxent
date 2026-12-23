#ifndef FLUX_EXPANDER_INTERNAL_H
#define FLUX_EXPANDER_INTERNAL_H

#include <stdbool.h>
#include <windows.h>
#include <xent/xent.h>
#include "store/flux_node_rec.h"

typedef struct FluxStore  FluxStore;
typedef struct FluxWindow FluxWindow;

typedef struct FluxExpanderState {
	XentNodeId               root;
	XentNodeId               header;
	XentNodeId               header_text;
	XentNodeId               content;
	XentCtx                 *ctx;
	FluxStore               *store;
	FluxWindow              *window;

	struct FluxSettingsBody *settings;
	XentNodeId               hosts [3];

	float                    width;
	float                    content_height;

	uint8_t                  direction;
	bool                     expanded;
	bool                     anim_active;
	bool                     anim_expanding;
	bool                     anim_started;
	DWORD                    anim_start;
	float                    shown;
	float                    anim_from;
	float                    anim_to;

	void                     (*on_toggle)(void *ctx, bool expanded);
	void                    *on_toggle_ctx;
} FluxExpanderState;

bool       flux_expander_isitems(FluxStore *store, XentNodeId node);
bool       flux_expander_bareedge(FluxStore *store, XentNodeId items, bool last);
XentNodeId flux_expander_itemshost(FluxStore *store, XentNodeId node, uint32_t slot);
uint32_t   flux_settingsexpander_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd);
uint32_t   flux_expander_collect(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd);

#endif
