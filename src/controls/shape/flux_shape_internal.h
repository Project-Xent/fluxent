#ifndef FLUX_SHAPE_INTERNAL_H
#define FLUX_SHAPE_INTERNAL_H

#include "controls/flux_module.h"
#include <xent/xent_display.h>
#include <xtk/xtk.h>

typedef struct FluxCanvasState {
	XentDl  *dl;
	uint64_t rev;
} FluxCanvasState;

typedef struct FluxPathCmd {
	uint8_t verb;
	float   f [7];
} FluxPathCmd;

typedef struct FluxParsedPath {
	FluxPathCmd *cmds;
	uint32_t     ncmd;
	uint32_t     cap;
	XentFillRule fill_rule;
	bool         has_fill_rule;
} FluxParsedPath;

typedef struct FluxShapeState {
	FluxControlType type;
	XentColor       fill;
	XentColor       stroke;
	XentLinearGrad  fill_grad;
	XentLinearGrad  stroke_grad;
	bool            has_fill_grad;
	bool            has_stroke_grad;
	float           stroke_width;
	float           miter_limit;
	XtkLineCap      start_cap;
	XtkLineCap      end_cap;
	XtkLineCap      dash_cap;
	XtkLineJoin     line_join;
	float           dash_offset;
	float          *dashes;
	uint32_t        ndash;
	XtkStretch      stretch;
	float           rx;
	float           ry;
	float           x1;
	float           y1;
	float           x2;
	float           y2;
	XentPoint      *points;
	uint32_t        npoint;
	XtkFillRule     fill_rule;
	char const     *path_str;
	FluxParsedPath  parsed;
	uint64_t        rev;
} FluxShapeState;

bool    flux_path_parse(FluxParsedPath *out, char const *s);
void    flux_path_free(FluxParsedPath *p);

bool    flux_canvas_shell(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_canvas_setdl(FluxStore *store, XentNodeId node, void const *data, uint32_t len);
void    flux_snap_canvas(FluxSnapCtx const *ctx);
XentDl *flux_canvas_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *local_bounds, FluxControlState const *state
);

bool    flux_shape_shellrect(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_shape_shellellipse(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_shape_shellline(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_shape_shellpolyline(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_shape_shellpolygon(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool    flux_shape_shellpath(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
void    flux_shape_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node);
void    flux_snap_shape(FluxSnapCtx const *ctx);
XentDl *flux_shape_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *local_bounds, FluxControlState const *state
);

extern FluxPropHandler const flux_props_canvas [];
extern FluxPropHandler const flux_props_shape [];
extern FluxPropHandler const flux_props_rectangle [];
extern FluxPropHandler const flux_props_line [];
extern FluxPropHandler const flux_props_poly [];
extern FluxPropHandler const flux_props_path [];

#endif
