#ifndef FLUX_FIELD_H
#define FLUX_FIELD_H

#include "store/flux_node_rec.h"

#include <fluxent/flux_types.h>
#include <xent/xent.h>

#include <stdbool.h>

struct FluxRenderCtx;
struct XentDl;

typedef struct FluxFieldSnap {
	char const *header;
	char const *desc;
	float       header_h;
	float       desc_h;
	float       gap;
	float       line_h;
	uint8_t     tone;
} FluxFieldSnap;

typedef struct FluxField FluxField;

bool                     flux_field_setheader(FluxStore *store, XentCtx *ctx, XentNodeId node, char const *text);
bool                     flux_field_setdesc(FluxStore *store, XentCtx *ctx, XentNodeId node, char const *text);
bool                     flux_field_setmargin(FluxStore *store, XentCtx *ctx, XentNodeId node, XentInsets user);
void                     flux_field_free(FluxField *field);
void                     flux_field_syncall(FluxStore *store, XentCtx *ctx);
char const              *flux_field_header(FluxStore *store, XentNodeId node);
char const              *flux_field_desc(FluxStore *store, XentNodeId node);
void                     flux_field_snap(FluxFieldSnap *out, FluxNodeRec const *nd);
FluxRect                 flux_field_visual(FluxFieldSnap const *snap, FluxRect bounds);
struct XentDl *
flux_field_record(struct FluxRenderCtx const *rc, FluxFieldSnap const *snap, float w, float h, bool enabled, bool rtl);

#endif
