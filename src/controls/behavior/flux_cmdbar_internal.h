#ifndef FLUX_CMDBAR_INTERNAL_H
#define FLUX_CMDBAR_INTERNAL_H

#include "controls/behavior/flux_cmdbar.h"
#include "fluxent/flux_types.h"

FluxAppBarItemState *flux_cmdbar_item(FluxStore *store, XentNodeId node);
bool                 flux_cmdbar_moved(FluxCmdBarState const *b, XentNodeId node);
void                 flux_cmdbar_open(FluxCmdBarState *b, bool open, bool user, bool keyboard);
void                 flux_cmdbar_execute(FluxAppBarItemState *d);
void                 flux_cmdbar_repaint(FluxCmdBarState const *b);

bool                 flux_cmdbar_ovfcreate(FluxCmdBarState *b);
void                 flux_cmdbar_ovfdestroy(FluxCmdBarState *b);
void                 flux_cmdbar_ovfbuild(FluxCmdBarState *b);
void                 flux_cmdbar_ovfshow(FluxCmdBarState *b);
bool                 flux_cmdbar_ovfkey(FluxCmdBarState *b, FluxKey key);
int                  flux_cmdbar_ovfedge(FluxCmdBarState const *b, bool last);

#endif
