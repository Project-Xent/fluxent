#ifndef FLUX_INIT_CONTAINER_H
#define FLUX_INIT_CONTAINER_H

#include "controls/state/flux_settings_state.h"
#include "fluxent/fluxent.h"
#include "controls/state/flux_component_state.h"
#include "store/flux_node_rec.h"
#include "controls/behavior/flux_refresh_internal.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct FluxContainerDesc {
	XentCtx   *ctx;
	FluxStore *store;
	XentNodeId parent;
} FluxContainerDesc;

XentNodeId flux_scroll_init(FluxContainerDesc const *info);
void       flux_scroll_measure(XentCtx const *ctx, XentNodeId node, FluxScrollState *sd);
void       flux_scroll_datadestroy(void *data);
void       flux_scroll_wheelanimate(FluxScrollState *sd, FluxWindow *window, float x, float y);
void       flux_scroll_request(FluxStore *store, XentNodeId node, float x, float y);
bool       flux_scroll_sync(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd);
void       flux_scroll_report(FluxStore *store, XentNodeId node);
void       flux_scroll_reportmoved(FluxStore *store, XentNodeId node);

typedef struct FluxExpanderDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxWindow *window;
	char const *header;
	bool        expanded;
	float       width;
	float       content_height;
	void        (*on_toggle)(void *, bool);
	void       *userdata;
	XentNodeId *out_content;
	XentNodeId *out_header;
} FluxExpanderDesc;

XentNodeId flux_expander_init(FluxExpanderDesc const *info);

XentNodeId flux_expbody_node(FluxStore *store, XentNodeId id);

typedef struct FluxSettingsCardDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxInput  *input;
	FluxWindow *window;
} FluxSettingsCardDesc;

XentNodeId flux_settingscard_init(FluxSettingsCardDesc const *info);
XentNodeId flux_settingsexpander_init(FluxSettingsCardDesc const *info);
void       flux_settingscard_retarget(FluxStore *store, XentNodeId node);
void       flux_settingscard_setclickable(FluxStore *store, XentNodeId node, bool clickable);
void       flux_settingscard_setaction(FluxStore *store, XentNodeId node, bool visible);
void       flux_settingscard_settip(FluxStore *store, XentNodeId node, char const *tip);
void       flux_settingscard_setalign(FluxStore *store, XentNodeId node, XtkSettingsAlign align);
void       flux_settingscard_placed(FluxStore *store, XentNodeId node);
struct FluxNodeRec;
uint32_t          flux_settingscard_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, struct FluxNodeRec *nd);
FluxSettingsBody *flux_settings_of(FluxStore *store, XentNodeId node);
void              flux_settings_setpart(FluxStore *store, XentNodeId node, FluxSettingsPartKind kind, char const *text);
void              flux_settings_enable(FluxStore *store, XentNodeId node, bool enabled);
void              flux_settings_setwrap(FluxStore *store, XentNodeId node, float width, bool no_icon);
XentNodeId        flux_settings_slot(FluxStore *store, XentNodeId node, uint32_t slot);
void              flux_settings_slotchanged(FluxStore *store, XentNodeId node);
char const       *flux_settings_header(FluxStore *store, XentNodeId node);
char const       *flux_settings_uiacontent(FluxStore *store, XentNodeId node);

typedef struct FluxSplitViewDesc {
	XentCtx           *ctx;
	FluxStore         *store;
	struct FluxWindow *window;
	XentNodeId         parent;
	int                display_mode;
	int                pane_placement;
	bool               pane_open;
	float              open_pane_length;
	float              compact_pane_length;
} FluxSplitViewDesc;

XentNodeId flux_splitview_init(FluxSplitViewDesc const *info);

XentNodeId flux_splitbody_init(XentCtx *ctx, FluxStore *store, XentNodeId parent);

XentNodeId flux_splitpane_init(XentCtx *ctx, FluxStore *store, XentNodeId parent);

void       flux_splitview_sync(XentCtx *ctx, XentNodeId node, struct FluxNodeRec *nd);

void       flux_splitview_setopen(FluxStore *store, XentNodeId id, bool open);

void       flux_splitview_configure(
  FluxStore *store, XentNodeId id, int display_mode, int placement, float open_len, float compact_len
);
void flux_splitview_setoverlay(FluxStore *store, XentNodeId id, uint32_t mode);

typedef struct FluxRefreshContainerDesc {
	XentCtx          *ctx;
	FluxStore        *store;
	XentNodeId        parent;
	FluxWindow       *window;
	FluxPullDirection direction;
	float             visualizer_size;
	float             threshold_ratio;
	void              (*on_refresh)(void *ud, int direction);
	void             *userdata;
} FluxRefreshContainerDesc;

XentNodeId flux_refresh_init(FluxRefreshContainerDesc const *info);
XentNodeId flux_refresh_contentnode(FluxStore *store, XentNodeId id);
void       flux_refresh_setdirection(FluxStore *store, XentNodeId id, FluxPullDirection dir);
void       flux_refresh_setvisualizersize(FluxStore *store, XentNodeId id, float size);
void       flux_refresh_setthresholdratio(FluxStore *store, XentNodeId id, float ratio);
void       flux_refresh_setrefreshing(FluxStore *store, XentNodeId id, bool refreshing);

bool flux_refresh_touchpull(FluxStore *store, XentNodeId id, float new_sx, float new_sy, float max_x, float max_y);

void flux_refresh_touchrelease(FluxStore *store, XentNodeId id);

void flux_refresh_touchcancel(FluxStore *store, XentNodeId id);

#endif
