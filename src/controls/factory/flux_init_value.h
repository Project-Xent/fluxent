#ifndef FLUX_INIT_VALUE_H
#define FLUX_INIT_VALUE_H

#include "fluxent/fluxent.h"
#include "controls/state/flux_component_state.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct FluxSliderDesc {
	XentCtx   *ctx;
	FluxStore *store;
	XentNodeId parent;
	float      min;
	float      max;
	float      value;
	void       (*on_change)(void *, float);
	void      *userdata;
} FluxSliderDesc;

typedef struct FluxProgressDesc {
	XentCtx   *ctx;
	FluxStore *store;
	XentNodeId parent;
	float      value;
	float      max_value;
	float      min_value;
	FluxTheme *theme;
} FluxProgressDesc;

XentNodeId flux_slider_init(FluxSliderDesc const *info);

XentNodeId flux_progress_init(FluxProgressDesc const *info);
void       flux_progress_sync(XentCtx *ctx, XentNodeId node, FluxNodeRec *nd);

XentNodeId flux_progressring_init(FluxProgressDesc const *info);

typedef struct FluxRatingDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	double      value;
	int         max_rating;
	double      placeholder_value;
	int         initial_set_value;
	bool        is_clear_enabled;
	bool        is_read_only;
	char const *caption;
	double      item_spacing;
	double      star_size;
	void        (*on_change)(void *ctx, double value, int stars);
	void       *userdata;
} FluxRatingDesc;

XentNodeId flux_rating_init(FluxRatingDesc const *info);
void       flux_rating_retarget(FluxStore *store, XentNodeId id);

void       flux_rating_setvalue(FluxStore *store, XentNodeId id, double value);

void       flux_rating_setmax(FluxStore *store, XentNodeId id, int max_rating);

void       flux_rating_setcaption(FluxStore *store, XentNodeId id, char const *caption);

void       flux_rating_setreadonly(FluxStore *store, XentNodeId id, bool read_only);
void       flux_rating_setbehavior(
  FluxStore *store, XentNodeId id, double placeholder, int initial_value, bool clear_enabled
);
void flux_rating_setglyph(FluxStore *store, XentNodeId id, char const *glyph, FluxRatingIcon icon);
void flux_rating_setimage(FluxStore *store, XentNodeId id, char const *path, FluxRatingIcon icon);

typedef struct FluxScrollBarDesc {
	XentCtx                 *ctx;
	FluxStore               *store;
	XentNodeId               parent;
	FluxScrollBarOrientation orientation;
	double                   minimum;
	double                   maximum;
	double                   value;
	double                   viewport_size;
	void                     (*on_scroll)(void *ctx, double value, FluxScrollEventType type);
	void                    *userdata;
} FluxScrollBarDesc;

XentNodeId flux_scrollbar_init(FluxScrollBarDesc const *info);
void       flux_scrollbar_retarget(XentCtx *ctx, FluxStore *store, XentNodeId id);

void       flux_scrollbar_setvalue(FluxStore *store, XentNodeId id, double value);
void       flux_scrollbar_setminimum(FluxStore *store, XentNodeId id, double minimum);
void       flux_scrollbar_setmaximum(FluxStore *store, XentNodeId id, double maximum);
void       flux_scrollbar_setviewport(FluxStore *store, XentNodeId id, double viewport);
void       flux_scrollbar_setorientation(XentCtx *ctx, FluxStore *store, XentNodeId id, uint32_t orientation);
void       flux_scrollbar_setindicator(FluxStore *store, XentNodeId id, uint32_t indicator);
void       flux_scrollbar_setsmallchange(FluxStore *store, XentNodeId id, float change);
void       flux_scrollbar_setlargechange(FluxStore *store, XentNodeId id, float change);
void       flux_scrollbar_setenabled(FluxStore *store, XentNodeId id, bool enabled);

#endif
