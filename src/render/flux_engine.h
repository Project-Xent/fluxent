#ifndef FLUX_ENGINE_H
#define FLUX_ENGINE_H

#include "flux_render_snap.h"
#include <fluxent/flux_node_store.h>

typedef struct FluxRenderCtx FluxRenderCtx;
typedef struct FluxEngine    FluxEngine;
typedef struct XtkBackend    XtkBackend;

typedef struct FluxControlState {
	uint8_t hovered;
	uint8_t pressed;
	uint8_t focused;
	uint8_t enabled;
	uint8_t pointer_type;
} FluxControlState;

typedef enum FluxCommandPhase
{
	FLUX_PHASE_MAIN,
	FLUX_PHASE_OVERLAY,
} FluxCommandPhase;

typedef enum FluxClipAction
{
	FLUX_CLIP_NONE,
	FLUX_CLIP_PUSH,
	FLUX_CLIP_POP,
	FLUX_CLIP_PUSH_TRANSFORM,
	FLUX_CLIP_POP_TRANSFORM,
	FLUX_CLIP_SHADOW,
} FluxClipAction;

typedef struct FluxRenderCommand {
	FluxRenderSnap   snapshot;
	FluxRect         bounds;
	FluxControlState state;
	FluxCommandPhase phase;
	FluxClipAction   clip_action;
	float            scroll_x;
	float            scroll_y;
	float            scale_x;
	float            scale_y;
	float            pivot_x;
	float            pivot_y;
	float            opacity;
	float            translate_x;
	float            translate_y;
	float            rotate_x;
	float            rotate_y;
	float            rotate_z;
	bool             clip_subtree;
	bool             has_layer;
	float            clip_radius;
} FluxRenderCommand;

typedef void               (*FluxDegradedFn)(void *ctx);

XENT_NODISCARD FluxEngine *flux_engine_create(FluxStore *store);

void                       flux_engine_destroy(FluxEngine *eng);

void                       flux_engine_ondegraded(FluxEngine *eng, FluxDegradedFn cb, void *ctx);

void                       flux_engine_collect(FluxEngine *eng, XentCtx *ctx, XentNodeId root, bool window_active);

void                       flux_engine_noteremoved(FluxEngine *eng, XentNodeId id);

void                       flux_engine_invalidatefull(FluxEngine *eng);

bool                       flux_engine_dirtyrect(
  FluxEngine const *eng, uint64_t env_hash, float max_w, float max_h, bool double_buffered, FluxRect *out_draw
);

void                     flux_engine_finishframe(FluxEngine *eng, uint64_t env_hash);

uint32_t                 flux_engine_ncmd(FluxEngine const *eng);

FluxRenderCommand const *flux_engine_cmd(FluxEngine const *eng, uint32_t index);

void                     flux_engine_execute(FluxEngine const *eng, FluxRenderCtx const *rc);

void flux_engine_executeclipped(FluxEngine const *eng, FluxRenderCtx const *rc, FluxRect const *clip);

void flux_engine_pushtransform(FluxEngine *eng, FluxRenderCommand const *xform);

void flux_engine_poptransform(FluxEngine *eng, bool has_layer);

void flux_engine_pushshadow(FluxEngine *eng, FluxRect bounds, float z_elevation, float opacity, float corner_radius);

void flux_engine_collectsubtree(
  FluxEngine *eng, XentCtx *ctx, XentNodeId node, float scroll_x, float scroll_y, bool include_hidden
);

#endif
