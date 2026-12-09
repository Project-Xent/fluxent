#ifndef FLUX_DMANIP_SYNC_H
#define FLUX_DMANIP_SYNC_H

#include "fluxent/flux_node_store.h"
#include "flux_dmanip.h"
#include <xent/xent.h>

typedef struct FluxInput FluxInput;

void flux_dmanip_synctree(FluxDManip *dmanip, XentCtx *ctx, FluxStore *store, XentNodeId root, float scale);

bool flux_dmanip_panhandoff(FluxDManip *dmanip, FluxInput *input, FluxStore *store, uint32_t pointer_id);
bool flux_dmanip_contact(FluxStore *store, XentNodeId node, uint32_t pointer_id);

void flux_dmanip_cleanuptree(XentCtx *ctx, FluxStore *store, XentNodeId root);

void flux_dmanip_vprelease(FluxStore *store, XentNodeId node);

#endif
