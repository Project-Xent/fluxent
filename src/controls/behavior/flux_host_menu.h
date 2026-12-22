#ifndef FLUX_HOST_MENU_H
#define FLUX_HOST_MENU_H

#include "controls/factory/flux_control_build.h"
#include "fluxent/flux_popup.h"
#include "fluxent/flux_tooltip.h"

#include <windows.h>

typedef struct FluxMenu FluxMenu;

bool       flux_host_menuflybuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool       flux_host_menuitembuild(XentCtx *ctx, FluxStore *store, XentNodeId node);
bool       flux_host_flyoutbuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);
bool       flux_host_tooltipbuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env);

void       flux_host_menuflysettext(FluxStore *store, XentNodeId node, char const *text);
void       flux_host_menuflysetplacement(FluxStore *store, XentNodeId node, uint32_t placement);
void       flux_host_menuflysetshowmode(FluxStore *store, XentNodeId node, uint32_t mode);
void       flux_host_menuflysetoverlay(FluxStore *store, XentNodeId node, uint32_t mode);
void       flux_host_menuflysetopenanim(FluxStore *store, XentNodeId node, bool enabled);
void       flux_host_menuflysetopen(FluxStore *store, XentNodeId node, bool open);

void       flux_host_menuitemsettext(FluxStore *store, XentNodeId node, char const *text);
void       flux_host_menuitemseticon(FluxStore *store, XentNodeId node, char const *icon);
void       flux_host_menuitemsetenabled(FluxStore *store, XentNodeId node, bool enabled);
void       flux_host_menuitemsetkind(FluxStore *store, XentNodeId node, uint32_t kind);
void       flux_host_menuitemsetchecked(FluxStore *store, XentNodeId node, bool checked);
void       flux_host_menuitemsetgroup(FluxStore *store, XentNodeId node, char const *group);
void       flux_host_menuitemsetaccel(FluxStore *store, XentNodeId node, char const *accel);

XentNodeId flux_host_flyoutcontent(FluxStore *store, XentNodeId node);
void       flux_host_flyoutsync(FluxStore *store, XentNodeId node);
void       flux_host_flyoutsetopen(FluxStore *store, XentNodeId node, bool open);
void       flux_host_flyoutsetenabled(FluxStore *store, XentNodeId node, bool enabled);
void       flux_host_flyoutsetplacement(FluxStore *store, XentNodeId node, uint32_t placement);
void       flux_host_flyoutsetshowmode(FluxStore *store, XentNodeId node, uint32_t mode);
void       flux_host_flyoutsetoverlay(FluxStore *store, XentNodeId node, uint32_t mode);
void       flux_host_flyoutsetopenanim(FluxStore *store, XentNodeId node, bool enabled);
void       flux_host_flyoutsetoffset(FluxStore *store, XentNodeId node, float x, float y);
void       flux_host_flyoutsettargetid(FluxStore *store, XentNodeId node, char const *target_id);

void       flux_host_tooltipsync(FluxStore *store, XentNodeId node);
void       flux_host_tooltipsettext(FluxStore *store, XentNodeId node, char const *text);
void       flux_host_tooltipsetenabled(FluxStore *store, XentNodeId node, bool enabled);
void       flux_host_tooltipsetplacement(FluxStore *store, XentNodeId node, uint32_t placement);
void       flux_host_tooltipsetoffset(FluxStore *store, XentNodeId node, float x, float y);
void       flux_host_tooltipsettargetid(FluxStore *store, XentNodeId node, char const *target_id);
/** Requests the tooltip of `node` or its nearest ancestor that has one; false when there is none. */
bool flux_host_tooltiprequest(FluxTooltip *tt, FluxWindow *window, FluxStore *store, XentNodeId node, bool keyboard);

void flux_host_menusyncfly(FluxStore *store, XentNodeId node);
XentNodeId flux_host_menuowner(FluxStore *store, XentNodeId node);
void       flux_host_menusyncbar(FluxStore *store, XentNodeId node);
XentNodeId flux_host_menuflyparent(FluxStore *store, XentNodeId node);

bool       flux_host_menuflyvisible(FluxStore *store, XentNodeId node);
void       flux_host_menuflydismiss(FluxStore *store, XentNodeId node);
void       flux_host_menuflyshowat(
  FluxStore *store, XentNodeId node, HWND anchor_hwnd, XentNodeId anchor_node, FluxPlacement def_place, bool keyboard
);
bool flux_host_flyoutvisible(FluxStore *store, XentNodeId node);
void flux_host_flyoutdismiss(FluxStore *store, XentNodeId node);
void flux_host_flyoutshowat(FluxStore *store, XentNodeId node, HWND anchor_hwnd, XentNodeId anchor_node);

#endif
