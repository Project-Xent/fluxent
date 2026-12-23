#ifndef FLUX_LIST_INTERNAL_H
#define FLUX_LIST_INTERNAL_H

#include "store/flux_node_rec.h"
#include "controls/state/flux_list_view_state.h"
#include "controls/state/flux_scroll_state.h"

typedef struct FluxFlowCursor {
	int   line;
	float y;
	float h;
	float gap;
} FluxFlowCursor;

FluxScrollState   *flux_list_scroll(FluxListViewState const *ld);
FluxListItemState *flux_list_item(FluxListViewState const *ld, XentNodeId node);
XentNodeId         flux_list_nextrow(FluxListViewState const *ld, XentNodeId child);
void               flux_list_layoutblock(FluxListViewState *ld);
void               flux_list_release(FluxListViewState *ld);
void               flux_list_report(FluxListViewState *ld, int lead);
void               flux_list_bandenable(FluxListViewState *ld, bool on);

bool               flux_list_measured(FluxListViewState const *ld);
float              flux_list_pitch(FluxListViewState const *ld);
float              flux_list_rowy(FluxListViewState const *ld, int row);
float              flux_list_rowh(FluxListViewState const *ld, int row);
float              flux_list_itemsize(FluxListViewState const *ld, FluxListItemState const *it);
float              flux_list_sizefor(FluxListViewState const *ld, FluxListItemState const *it, int row);
bool               flux_flow_advance(FluxFlowCursor *at, int line, float h);
int                flux_list_rowat(FluxListViewState const *ld, float y);
float              flux_list_extent(FluxListViewState const *ld);
void               flux_list_flowseed(FluxListViewState *ld, int first, int last);
bool               flux_list_flowsync(FluxListViewState *ld);

XentNodeId flux_list_tabwithin(XentCtx const *ctx, XentNodeId host, XentNodeId header, XentNodeId from, XentNodeId to);
void       flux_list_bindtab(FluxListViewState *ld);

void       flux_ranges_clear(FluxListViewState *ld);
bool       flux_ranges_contains(FluxListViewState const *ld, int index);
void       flux_ranges_add(FluxListViewState *ld, int first, int last);
void       flux_ranges_remove(FluxListViewState *ld, int index);
void       flux_ranges_cut(FluxListViewState *ld, int lo, int hi);
void       flux_ranges_xor(FluxListViewState *ld, int lo, int hi);
bool       flux_list_setselranges(FluxStore *store, XentNodeId list, void const *data, uint32_t len);
XtkSelRange const *flux_list_selranges(FluxStore *store, XentNodeId list, uint32_t *out_count);

bool               flux_list_grouped(FluxListViewState const *ld);
int                flux_list_groupofrow(FluxListViewState const *ld, int row);
int                flux_list_itemofrow(FluxListViewState const *ld, int row);
int                flux_list_rowofitem(FluxListViewState const *ld, int item);
int                flux_list_detached(FluxListViewState const *ld);
int                flux_list_headersin(FluxListViewState const *ld, int first, int end);
void               flux_list_relines(FluxListViewState *ld);
int                flux_list_lines(FluxListViewState const *ld);
bool               flux_list_lineheader(FluxListViewState const *ld, int line);
int                flux_list_lineof(FluxListViewState const *ld, int row);
int                flux_list_colof(FluxListViewState const *ld, int row);
int                flux_list_linefirst(FluxListViewState const *ld, int line);
int                flux_list_linelast(FluxListViewState const *ld, int line);
bool               flux_list_setgroups(FluxListViewState *ld, void const *sizes, int count);

#endif
