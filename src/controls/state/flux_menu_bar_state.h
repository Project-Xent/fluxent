#ifndef FLUX_MENU_BAR_DATA_H
#define FLUX_MENU_BAR_DATA_H

#include <xent/xent.h>
#include "store/flux_node_rec.h"

typedef struct FluxStore        FluxStore;
typedef struct FluxWindow       FluxWindow;
typedef struct FluxTheme        FluxTheme;
typedef struct FluxText         FluxText;
typedef struct FluxMenu         FluxMenu;
typedef struct FluxMenuBarState FluxMenuBarState;

#define FLUX_MENU_BAR_MAX_ITEMS 16

typedef struct FluxMenuItemVisual {
	char const *label;
	bool        open;
} FluxMenuItemVisual;

typedef struct FluxMenuBarItem {
	FluxMenuItemVisual visual;
	FluxMenuBarState  *bar;
	XentNodeId         node;
	XentNodeId         access_key_source;
	FluxMenu          *flyout;
	int                index;
	bool               owns_flyout;
} FluxMenuBarItem;

struct FluxMenuBarState {
	XentCtx        *ctx;
	FluxStore      *store;
	FluxWindow     *window;
	FluxTheme      *theme;
	FluxText       *text;
	XentNodeId      root;
	XentNodeId      items_host;
	XentNodeId      wire_host;
	FluxMenuBarItem items [FLUX_MENU_BAR_MAX_ITEMS];
	int             count;
	int             open_index;
};

#endif
