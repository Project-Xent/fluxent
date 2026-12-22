#ifndef FLUX_COLOR_PICKER_H
#define FLUX_COLOR_PICKER_H
#include <fluxent/flux_node_store.h>
#include <fluxent/flux_types.h>
#include <xtk/xtk.h>
#include <xtk/xtk_batch.h>
#include <xent/xent_display.h>

typedef struct FluxControlEnv   FluxControlEnv;
typedef struct FluxNodeRec      FluxNodeRec;
typedef struct FluxRenderCtx    FluxRenderCtx;
typedef struct FluxRenderSnap   FluxRenderSnap;
typedef struct FluxControlState FluxControlState;

typedef struct FluxColorPickerSnap {
	FluxColor color;
	FluxColor previous_color;
	float     hue, saturation, value;
	int16_t   min_hue, max_hue;
	int16_t   min_sat, max_sat;
	int16_t   min_val, max_val;
	uint8_t   spectrum;
	uint8_t   shape;
	bool      has_previous_color;
	bool      alpha, hsv, large;
	bool      spectrum_vis, preview_vis, slider_vis, alpha_slider_vis;
	bool      channel_input_vis, alpha_input_vis, hex_input_vis;
	bool      more_button, opened, more_hover, more_pressed, more_focus;
} FluxColorPickerSnap;

FluxColor   flux_color_fromhsv(float hue, float saturation, float value, float alpha);
void        flux_color_tohsv(FluxColor color, float *hue, float *saturation, float *value);
XentNodeId  flux_colorpicker_init(XentCtx *ctx, FluxStore *store, FluxControlEnv const *env);
void        flux_colorpicker_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node);
bool        flux_colorpicker_set(FluxStore *store, XentNodeId node, XtkPropertyId property, XtkValue const *value);
void        flux_colorpicker_sync(XentNodeId node, FluxNodeRec *nd);
void        flux_colorpicker_snapshot(FluxColorPickerSnap *out, void const *data);
char const *flux_colorpicker_label(int row, bool hsv);
XentDl     *flux_colorpicker_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
);
bool flux_colorpicker_sliderrecord(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
);
#endif
