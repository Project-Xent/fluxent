#ifndef FLUX_INFO_BAR_DATA_H
#define FLUX_INFO_BAR_DATA_H

#include <stdbool.h>
#include <xtk/xtk_types.h>

typedef XtkInfoBarSeverity FluxInfoBarSeverity;

#define FLUX_INFOBAR_INFORMATIONAL XTK_INFOBAR_INFORMATIONAL
#define FLUX_INFOBAR_SUCCESS       XTK_INFOBAR_SUCCESS
#define FLUX_INFOBAR_WARNING       XTK_INFOBAR_WARNING
#define FLUX_INFOBAR_ERROR         XTK_INFOBAR_ERROR

typedef struct FluxInfoBarState {
	FluxInfoBarSeverity severity;
	char const         *title;
	char const         *message;
	char const         *action_text;
	uint32_t            icon_glyph;
	float               action_w;
	bool                is_open;
	bool                is_closable;
	bool                icon_visible;
	bool                notify_open;
	void                (*on_close)(void *ctx);
	void               *on_close_ctx;
	void               *layout_ctx;
	XentNodeId          layout_node;
} FluxInfoBarState;

typedef struct FluxInfoBarLayout {
	XentRect title;
	XentRect message;
	XentRect action;
	float    width;
	float    height;
} FluxInfoBarLayout;

FluxInfoBarLayout flux_infobar_layout(FluxInfoBarState const *d, float bar_w);
void              flux_infobar_relayout(FluxInfoBarState *d);

#endif
