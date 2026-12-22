#ifndef FLUX_NAV_INTERNAL_H
#define FLUX_NAV_INTERNAL_H

#include "controls/state/flux_nav_view_state.h"

#define FLUX_NAV_TOP_MORE_W     40.0f
#define FLUX_NAV_TOP_GRID_PAD   4.0f
#define FLUX_NAV_TOP_CUSTOM_MIN 48.0f
#define FLUX_NAV_OVF_ROW_H      36.0f
// SplitView PaneRoot applies NavigationViewBorderThickness (1), cancelling PaneContentGrid's -1,3 horizontally
#define FLUX_NAV_GRID_MARGIN_Y  4.0f

void                  flux_nav_repaint(FluxNavViewState *d);
void                  flux_nav_animstart(FluxNavViewState *d);
void                  flux_nav_tweensnap(FluxNavTween *tw, float v);
bool                  flux_nav_closedcompact(FluxNavViewState const *d);
bool                  flux_nav_paneoverlay(FluxNavViewState const *d);
bool                  flux_nav_flyoutrepeater(FluxNavViewState const *d, FluxNavViewItem const *it);
float                 flux_nav_hostfullh(FluxNavViewState const *d, int parent);
float                 flux_nav_textw(FluxNavViewState const *d, char const *text, uint16_t weight);
void                  flux_nav_synchosts(FluxNavViewState *d);
void                  flux_nav_homehost(FluxNavViewState *d, FluxNavViewItem *it);
void                  flux_nav_grafthost(FluxNavViewState *d, FluxNavViewItem *it, bool on);
void                  flux_nav_place(FluxNavViewState *d, XentNodeId parent, XentNodeId node, XentNodeId before);
void                  flux_nav_applyselection(FluxNavViewState *d, int index, bool notify);
void                  flux_nav_refreshitems(FluxNavViewState *d);
uint8_t               flux_nav_drawdepth(FluxNavViewState const *d, FluxNavViewItem const *it);
bool                  flux_nav_showslabel(FluxNavViewState const *d, FluxNavViewItem const *it);
FluxRect              flux_nav_indicatorrect(FluxRect row, uint8_t place, uint8_t depth);
FluxNavIndicatorFrame flux_nav_indicatorframe(FluxNavViewItem const *it, bool rtl);

bool                  flux_nav_flyensure(FluxNavViewState *d);
void                  flux_nav_flyopen(FluxNavViewState *d, int owner);
void                  flux_nav_flyclose(FluxNavViewState *d);
void                  flux_nav_flyrefresh(FluxNavViewState *d);
void                  flux_nav_flydestroy(FluxNavViewState *d);
bool                  flux_nav_flyshows(FluxNavViewState const *d, FluxNavViewItem const *it);
bool                  flux_nav_flykey(FluxNavViewItem *it, FluxKey key);

void                  flux_nav_topsetup(FluxNavViewState *d);
void                  flux_nav_toplayout(FluxNavViewState *d, bool top);
void                  flux_nav_toparrange(FluxNavViewState *d);
void                  flux_nav_topbring(FluxNavViewState *d, int index);
float                 flux_nav_topitemw(FluxNavViewState const *d, FluxNavViewItem *it);
bool                  flux_nav_topkey(void *ctx, FluxKey key, bool down);

FluxNavViewState     *flux_nav_data(FluxStore *store, XentNodeId nav);
void                  flux_nav_settingssetup(FluxNavViewState *d);
void                  flux_nav_setsettingsvisible(FluxStore *store, XentNodeId nav, bool visible);
void                  flux_nav_setalwaysshowheader(FluxStore *store, XentNodeId nav, bool always);
void                  flux_nav_setbackbutton(FluxStore *store, XentNodeId nav, uint32_t visibility);
void                  flux_nav_setbackenabled(FluxStore *store, XentNodeId nav, bool enabled);
float                 flux_nav_overlaybuttonwidth(FluxNavViewState const *d);
float                 flux_nav_topbackwidth(FluxNavViewState const *d);
void                  flux_nav_setpanetitle(FluxStore *store, XentNodeId nav, char const *title);
void                  flux_nav_openforsearch(FluxNavViewState *d);
void                  flux_nav_onquery(FluxStore *store, XentNodeId origin, int chosen);
void                  flux_nav_emitexpand(FluxNavViewState *d, int index, bool expanded);
float                 flux_nav_badgew(uint8_t mode, int32_t value);

void                  flux_nav_chromesetup(FluxNavViewState *d);
void                  flux_nav_chromesync(FluxNavViewState *d);
bool                  flux_nav_chromesample(FluxNavViewState *d);
float                 flux_nav_chromewidth(FluxNavViewState const *d);
XentNodeId            flux_nav_slot(FluxStore *store, XentNodeId nav, uint32_t slot);
void                  flux_nav_slotchanged(FluxStore *store, XentNodeId node);

#endif
