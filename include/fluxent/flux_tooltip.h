#ifndef FLUX_TOOLTIP_H
#define FLUX_TOOLTIP_H

#include "flux_types.h"
#include "flux_window.h"
#include "flux_popup.h"
#include "flux_text.h"
#include "flux_theme.h"
#include "flux_node_store.h"
#include <xent/xent.h>

#define FLUX_TOOLTIP_MAX_WIDTH     320.0f
#define FLUX_TOOLTIP_FONT_SIZE     12.0f
#define FLUX_TOOLTIP_PAD_LEFT      9.0f
#define FLUX_TOOLTIP_PAD_TOP       6.0f
#define FLUX_TOOLTIP_PAD_RIGHT     9.0f
#define FLUX_TOOLTIP_PAD_BOTTOM    8.0f
#define FLUX_TOOLTIP_CORNER_RADIUS 4.0f
#define FLUX_TOOLTIP_BORDER_WIDTH  1.0f

typedef struct FluxTooltip  FluxTooltip;

XENT_NODISCARD FluxTooltip *flux_tooltip_create(FluxWindow *owner);

void                        flux_tooltip_destroy(FluxTooltip *tt);

void                        flux_tooltip_settext(FluxTooltip *tt, FluxText *tr);

void                        flux_tooltip_settheme(FluxTooltip *tt, FluxThemeColors const *theme, bool is_dark);

typedef void                (*FluxTooltipEventFn)(void *ctx, XentNodeId owner, bool opened);

typedef struct FluxTooltipRequest {
	XentNodeId         owner;
	char const        *text;
	FluxRect           owner_rect;  /**< Screen pixels; moving out of it and the open tooltip closes the tooltip. */
	FluxRect           target_rect; /**< Screen pixels; what a keyboard tooltip is placed against. */
	FluxPlacement      placement;   /**< AUTO follows the pointer. */
	float              offset_x;    /**< 0 keeps the default distance. */
	float              offset_y;
	bool               keyboard;
	bool               rtl;
	FluxTooltipEventFn event;
	void              *event_ctx;
} FluxTooltipRequest;

/** Opens a tooltip for `owner` after the system hover delay; repeating the current request does nothing. */
void       flux_tooltip_request(FluxTooltip *tt, FluxTooltipRequest const *request);

/** The pointer is over no owner: cancels a tooltip that has not opened yet, an open one stays. */
void       flux_tooltip_leave(FluxTooltip *tt);

/** Closes an open tooltip once the pointer left the area spanned by the tooltip and its owner. */
void       flux_tooltip_checkpointer(FluxTooltip *tt);

/** Closes an open tooltip whose owner is no longer at the place it opened for. */
void       flux_tooltip_trackowner(FluxTooltip *tt, FluxRect owner_rect);

XentNodeId flux_tooltip_owner(FluxTooltip const *tt);

/** Closes or cancels the tooltip; the pointer has to enter an owner again to bring it back. */
void       flux_tooltip_dismiss(FluxTooltip *tt);

void       flux_tooltip_showat(FluxTooltip *tt, char const *text, FluxRect anchor, FluxPlacement placement);
void       flux_tooltip_setrtl(FluxTooltip *tt, bool rtl);

bool       flux_tooltip_visible(FluxTooltip const *tt);

#endif
