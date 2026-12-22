#ifndef FLUX_INIT_MEDIA_H
#define FLUX_INIT_MEDIA_H

#include "fluxent/fluxent.h"
#include "controls/state/flux_component_state.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct FluxImageDesc {
	XentCtx         *ctx;
	FluxStore       *store;
	XentNodeId       parent;
	char const      *source;
	FluxImageStretch stretch;
} FluxImageDesc;

XentNodeId flux_image_init(FluxImageDesc const *info);
void       flux_image_bind(XentCtx *ctx, XentNodeId node, FluxImageState *im);
uint32_t   flux_image_sync(XentCtx *ctx, FluxStore *store, XentNodeId node, struct FluxNodeRec *nd);
uint32_t   flux_avatar_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, struct FluxNodeRec *nd);

typedef struct FluxInfoBadgeDesc {
	XentCtx          *ctx;
	FluxStore        *store;
	XentNodeId        parent;
	FluxInfoBadgeMode mode;
	int32_t           value;
} FluxInfoBadgeDesc;

XentNodeId flux_badge_init(FluxInfoBadgeDesc const *info);
void flux_badge_configure(FluxStore *store, XentNodeId id, FluxInfoBadgeMode mode, int32_t value, char const *icon);

typedef struct FluxPersonPictureDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	float       diameter;
	char const *display_name;
	char const *initials;
	char const *image_path;
	char const *badge_glyph;
	int         badge_number;
	bool        is_group;
} FluxPersonPictureDesc;

XentNodeId flux_avatar_init(FluxPersonPictureDesc const *info);

void       flux_avatar_setname(FluxStore *store, XentNodeId pp, char const *display_name);

void       flux_avatar_setinitials(FluxStore *store, XentNodeId pp, char const *initials);

void       flux_avatar_setimage(FluxStore *store, XentNodeId pp, char const *image_path);

void       flux_avatar_setbadge(FluxStore *store, XentNodeId pp, char const *badge_glyph, int badge_number);
void       flux_avatar_setbadgeimage(FluxStore *store, XentNodeId pp, char const *path);
void       flux_avatar_setbadgetext(FluxStore *store, XentNodeId pp, char const *text);

void       flux_avatar_setgroup(FluxStore *store, XentNodeId pp, bool is_group);

#endif
