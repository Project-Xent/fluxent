#ifndef FLUX_HOST_MENU_H
#define FLUX_HOST_MENU_H

#include "controls/factory/flux_control_build.h"

typedef struct FluxMenu FluxMenu;

bool       flux_host_menuflybuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool       flux_host_menuitembuild(XentCtx *ctx, FluxStore *store, XentNodeId node);

void       flux_host_menuflysettext(FluxStore *store, XentNodeId node, char const *text);
void       flux_host_menuitemsettext(FluxStore *store, XentNodeId node, char const *text);
void       flux_host_menuitemseticon(FluxStore *store, XentNodeId node, char const *icon);
void       flux_host_menuitemsetenabled(FluxStore *store, XentNodeId node, bool enabled);

void       flux_host_menusyncfly(FluxStore *store, XentNodeId node);
void       flux_host_menusyncbar(FluxStore *store, XentNodeId node);
XentNodeId flux_host_menuflyparent(FluxStore *store, XentNodeId node);

#endif
