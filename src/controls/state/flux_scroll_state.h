#ifndef FLUX_SCROLL_DATA_H
#define FLUX_SCROLL_DATA_H

#include <fluxent/flux_types.h>

#include <stdint.h>

typedef enum FluxScrollBarVis
{
	FLUX_SCROLL_AUTO,
	FLUX_SCROLL_ALWAYS,
	FLUX_SCROLL_NEVER,
} FluxScrollBarVis;

enum
{
	FLUX_SCROLL_INT_DRAG   = 1u << 0,
	FLUX_SCROLL_INT_TOUCH  = 1u << 1,
	FLUX_SCROLL_INT_DMANIP = 1u << 2,
};

typedef struct FluxScrollState {
	float              scroll_x;
	float              scroll_y;
	float              wheel_from_x, wheel_from_y;
	float              wheel_target_x, wheel_target_y;
	struct FluxWindow *wheel_window;
	unsigned long      wheel_start;
	uint8_t            wheel_active;
	float              content_w;
	float              content_h;
	FluxScrollBarVis   h_vis;
	FluxScrollBarVis   v_vis;
	uint8_t            h_locked;
	uint8_t            v_locked;
	uint8_t            h_mode_raw;
	uint8_t            v_mode_raw;
	uint8_t            h_vis_raw;
	uint8_t            v_vis_raw;
	float              h_anchor;
	float              v_anchor;
	XentNodeId         anchor_node;
	XentRect           anchor_bounds;
	XentSize           anchor_viewport;

	uint8_t            content_manual;

	uint8_t            virtualized;
	float              origin_x;
	float              origin_y;

	float              snap_y;

	uint8_t            reports;
	uint8_t            pin_end;
	uint8_t            user_moved;
	uint8_t            sent_early;
	uint8_t            settle_pending;
	uint8_t            report_scroll;
	uint8_t            interacting;
	float              reported_x;
	float              reported_y;
	float              max_x;
	float              max_y;

	uint8_t            rtl;
	uint8_t            mouse_over;
	float              mouse_local_x;
	float              mouse_local_y;
	uint8_t            drag_axis;
	uint8_t            v_up_pressed;
	uint8_t            v_dn_pressed;
	uint8_t            h_lf_pressed;
	uint8_t            h_rg_pressed;
	double             last_activity_time;

	void              *dmanip_viewport;
	void               (*on_offset_changed)(void *ctx);
	void              *on_offset_changed_ctx;
} FluxScrollState;

static float inline flux_scroll_offx(FluxScrollState const *sd) {
	return sd->rtl ? sd->origin_x - sd->scroll_x : sd->scroll_x - sd->origin_x;
}

static float inline flux_scroll_start(FluxScrollState const *sd, XentRect const *child, XentRect const *viewport) {
	return sd->rtl ? viewport->x + viewport->w - child->x - child->w : child->x - viewport->x;
}

static float inline flux_scroll_offy(FluxScrollState const *sd) { return sd->scroll_y - sd->origin_y; }

static void inline flux_scroll_offsetchanged(FluxScrollState *sd) {
	if (sd) sd->wheel_active = 0;
	if (sd && sd->on_offset_changed) sd->on_offset_changed(sd->on_offset_changed_ctx);
}

#endif
