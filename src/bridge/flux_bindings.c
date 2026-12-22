#include "flux_internal.h"

#include <controls/state/flux_checkbox_state.h>
#include <controls/state/flux_nav_view_state.h>
#include <fluxent/flux_host.h>
#include <fluxent/flux_node_store.h>
#include "store/flux_node_rec.h"
#include "a11y/flux_uia_ids.h"
#include "controls/flux_module.h"
#include <xtk/xtk_catalog.h>

static bool check_control(FluxControlType type) {
	return type == FLUX_CONTROL_CHECKBOX || type == FLUX_CONTROL_RADIO || type == FLUX_CONTROL_SWITCH;
}

typedef struct ActivationState {
	XentNodeId nav_root;
	int        nav_index;
	uint64_t   nav_revision;
	bool       handled;
} ActivationState;

uint32_t
flux_input_routeevent(XtkHost *host, XentNodeId node, XtkEventId id, XtkEventPayload payload, XtkEventCause cause) {
	if (!host || node == XENT_NODE_INVALID) return XTK_EVENT_CONTINUE;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) node,
	  .source         = ( XtkCtrl ) node,
	  .current_target = ( XtkCtrl ) node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	  .payload        = payload,
	};
	return flux_host_route(host, &event);
}

static void route_check_activation(XtkHost *host, XentNodeId node, FluxNodeRec *data, XtkEventCause cause) {
	FluxCheckboxState *check = data ? ( FluxCheckboxState * ) data->component_data : NULL;
	bool checked = check ? check->state == FLUX_CHECK_CHECKED : xent_sem_checked(flux_host_context(host), node) == 1;
	if (check) {
		xent_sem_setchecked(flux_host_context(host), node, check->state == FLUX_CHECK_INDETERMINATE ? 2 : checked);
		if (check->on_change) check->on_change(check->on_change_ctx, check->state);
	}
	flux_input_routeevent(
	  host, node, XTK_EVENT_CHANGE_BOOL, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = checked}, cause
	);
	if (!check || data->component_type != FLUX_CONTROL_CHECKBOX) return;
	flux_input_routeevent(
	  host, node, XTK_EVENT_CHANGE_I32, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = check->state}, cause
	);
}

void flux_input_routeinvoke(XtkHost *host, XentNodeId node, XtkEventCause cause) {
	flux_input_routeevent(host, node, XTK_EVENT_INVOKE, (XtkEventPayload) {0}, cause);
}

static void route_nav_select(XtkHost *host, XentNodeId root, XentNodeId item, int index, XtkEventCause cause) {
	XtkEvent event = {
	  .id             = XTK_EVENT_SELECT,
	  .target         = ( XtkCtrl ) root,
	  .source         = ( XtkCtrl ) root,
	  .current_target = ( XtkCtrl ) root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = index},
	};
	flux_host_route(host, &event);
}

static FluxNavViewItem *activation_nav_item(FluxNodeRec *data) {
	if (!data || data->component_type != FLUX_CONTROL_NAV_VIEW_ITEM) return NULL;
	return ( FluxNavViewItem * ) data->component_data;
}

static ActivationState activation_state(FluxNodeRec *data) {
	FluxNavViewItem *item = activation_nav_item(data);
	return (ActivationState) {
	  .nav_root     = item && item->nav ? item->nav->root : XENT_NODE_INVALID,
	  .nav_index    = item ? item->index : -1,
	  .nav_revision = item && item->nav ? item->nav->selection_revision : 0u,
	  .handled      = data && data->behavior.on_click,
	};
}

static bool activation_route_nav(XtkHost *host, FluxNodeRec *data, ActivationState const *before, XtkEventCause cause) {
	FluxNavViewItem *item = activation_nav_item(data);
	if (!item
	    || !item->nav
	    || item->nav->root != before->nav_root
	    || item->index != before->nav_index
	    || item->nav->selection_revision == before->nav_revision)
		return false;
	route_nav_select(host, before->nav_root, item->node, before->nav_index, cause);
	return true;
}

void flux_input_routeactivation(XtkHost *host, FluxStore *store, XentNodeId node, XtkEventCause cause) {
	if (!host || !store || node == XENT_NODE_INVALID) return;
	FluxNodeRec        *data   = flux_store_find(store, node);
	ActivationState     before = activation_state(data);
	FluxUiaHooks const *uia    = flux_module_uia(store, node);
	if (uia && uia->invoked) flux_uia_note(store, node, -1, FLUX_UIA_EVT_INVOKED);
	if (before.handled) data->behavior.on_click(data->behavior.on_click_ctx);
	data = flux_store_find(store, node);
	if (activation_route_nav(host, data, &before, cause)) return;
	if (check_control(flux_node_type(store, node))) {
		route_check_activation(host, node, data, cause);
		return;
	}
	if (!before.handled) flux_input_routeinvoke(host, node, cause);
}
