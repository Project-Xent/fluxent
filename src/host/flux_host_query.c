#include "flux_host_internal.h"
#include <stdlib.h>
#include <fluxent/flux_app.h>
#include "controls/factory/flux_init_items.h"

static bool types_ensure(FluxHostState *R, uint32_t index) {
	if (index < R->types_cap) return true;
	uint32_t cap = R->types_cap ? R->types_cap * 2u : 64u;
	while (cap <= index) {
		if (cap > UINT32_MAX / 2u) return false;
		cap *= 2u;
	}
	XtkCtrlId *n = ( XtkCtrlId * ) xtk_alloc_resize(R->types, sizeof(*n) * cap);
	if (!n) return false;
	memset(n + R->types_cap, 0, sizeof(*n) * (cap - R->types_cap));
	R->types     = n;
	R->types_cap = cap;
	return true;
}

bool flux_host_typesset(FluxHostState *R, XentNodeId node, XtkCtrlId type) {
	uint32_t index = xent_node_index(node);
	if (!types_ensure(R, index)) return false;
	R->types [index] = type;
	return true;
}

XtkCtrlId flux_host_typesget(FluxHostState const *R, XentNodeId node) {
	uint32_t index = xent_node_index(node);
	if (index >= R->types_cap) return XTK_CTRL_ID_INVALID;
	return R->types [index];
}

static bool invalidate_ensure(FluxHostState *R, uint32_t index) {
	if (index < R->invalidate_cap) return true;
	uint32_t cap = R->invalidate_cap ? R->invalidate_cap * 2u : 64u;
	while (cap <= index) {
		if (cap > UINT32_MAX / 2u) return false;
		cap *= 2u;
	}
	uint32_t *n = ( uint32_t * ) xtk_alloc_resize(R->invalidate, sizeof(*n) * cap);
	if (!n) return false;
	memset(n + R->invalidate_cap, 0, sizeof(*n) * (cap - R->invalidate_cap));
	R->invalidate     = n;
	R->invalidate_cap = cap;
	return true;
}

bool flux_host_noteinvalidate(FluxHostState *R, XtkCtrl control, uint32_t mask) {
	if (!mask) return true;
	if (control == XTK_CTRL_INVALID) {
		R->pending_invalidation |= mask;
		return true;
	}
	uint32_t index = xent_node_index(flux_host_asnode(control));
	if (!invalidate_ensure(R, index)) return false;
	R->invalidate [index]   |= mask;
	R->pending_invalidation |= mask;
	return true;
}

static PendingInvalidation *staged_invalidation(Prepare *P, XtkCtrl control) {
	for (uint32_t i = 0; i < P->invalidation_count; i++)
		if (P->invalidations [i].control == control) return P->invalidations + i;
	return NULL;
}

static bool grow_staged_invalidations(Prepare *P) {
	if (P->invalidation_count < P->invalidation_cap) return true;
	if (P->invalidation_cap > UINT32_MAX / 2u) return false;

	uint32_t             cap = P->invalidation_cap ? P->invalidation_cap * 2u : 8u;
	PendingInvalidation *next;
	if (P->invalidations == P->invalidation_inline) {
		next = ( PendingInvalidation * ) xtk_alloc(sizeof(*next) * cap);
		if (next) memcpy(next, P->invalidation_inline, sizeof(*next) * P->invalidation_count);
	}
	else next = ( PendingInvalidation * ) xtk_alloc_resize(P->invalidations, sizeof(*next) * cap);
	if (!next) return false;

	P->invalidations    = next;
	P->invalidation_cap = cap;
	return true;
}

bool flux_host_stageinvalidate(Prepare *P, XtkCtrl control, uint32_t mask) {
	if (!mask) return true;
	PendingInvalidation *old = staged_invalidation(P, control);
	if (old) {
		old->mask |= mask;
		return true;
	}
	if (!grow_staged_invalidations(P)) return false;
	P->invalidations [P->invalidation_count++] = (PendingInvalidation) {.control = control, .mask = mask};
	return true;
}

bool flux_host_stagepropinvalidation(Prepare *P, XtkCtrl control, XtkPropertyId id) {
	XtkPropDesc const *prop = xtk_catalog_property(id);
	return !prop || flux_host_stageinvalidate(P, control, prop->invalidates);
}

bool flux_host_stagelifecycle(Prepare *P, XtkCtrl control, bool create) {
	XtkCtrlId          type = flux_host_typesget(P->R, flux_host_asnode(control));
	XtkCtrlDesc const *desc = xtk_catalog_control(type);
	if (!desc && P->R->comp) desc = xtk_comp_desc(P->R->comp, type);
	if (!desc) return true;
	return flux_host_stageinvalidate(P, control, create ? desc->create_invalidates : desc->destroy_invalidates);
}

bool flux_host_prepareinvalidations(Prepare *P) {
	uint32_t max_index = 0u;
	for (uint32_t i = 0; i < P->invalidation_count; i++) {
		XtkCtrl control = P->invalidations [i].control;
		if (control == XTK_CTRL_INVALID) continue;
		uint32_t index = xent_node_index(flux_host_asnode(control));
		if (index > max_index) max_index = index;
	}
	return max_index == 0u || invalidate_ensure(P->R, max_index);
}

void flux_host_publishinvalidations(Prepare *P) {
	for (uint32_t i = 0; i < P->invalidation_count; i++) {
		PendingInvalidation const *entry  = &P->invalidations [i];
		P->R->pending_invalidation       |= entry->mask;
		if (!flux_host_nodelive(P->R, entry->control)) continue;
		uint32_t index            = xent_node_index(flux_host_asnode(entry->control));
		P->R->invalidate [index] |= entry->mask;
	}
}

typedef struct PurgeSet {
	XtkCtrl *controls;
	uint32_t count;
	uint32_t cap;
	uint32_t max_index;
} PurgeSet;

static void purge_remember(FluxHostState *R, PurgeSet *set, XtkCtrl control) {
	if (set->count == set->cap) {
		uint32_t next = set->cap ? set->cap * 2u : 64u;
		XtkCtrl *grow = ( XtkCtrl * ) realloc(set->controls, ( size_t ) next * sizeof(XtkCtrl));
		if (!grow) {
			flux_host_clearprops(R, control);
			return;
		}
		set->controls = grow;
		set->cap      = next;
	}
	set->controls [set->count++] = control;
	uint32_t index               = xent_node_index(flux_host_asnode(control));
	if (index > set->max_index) set->max_index = index;
}

static void purge_sidecar_node(FluxHostState *R, PurgeSet *set, XtkCtrl control) {
	if (R->comp) xtk_comp_dropinst(R->comp, control);
	flux_host_clearsubs(R, control);
	uint32_t index = xent_node_index(flux_host_asnode(control));
	if (index < R->invalidate_cap) R->invalidate [index] = 0u;
	purge_remember(R, set, control);
}

static void purge_subtree_walk(FluxHostState *R, PurgeSet *set, XentNodeId node) {
	for (XentNodeId child = xent_node_first(R->ctx, node); child != XENT_NODE_INVALID;
	  child               = xent_node_next(R->ctx, child))
		purge_subtree_walk(R, set, child);
	purge_sidecar_node(R, set, flux_host_ascontrol(node));
}

static void purge_props(FluxHostState *R, PurgeSet const *set) {
	uint32_t nbits = set->max_index + 1u;
	uint8_t *bits  = ( uint8_t * ) calloc((( size_t ) nbits + 7u) / 8u, 1u);
	if (!bits) {
		for (uint32_t i = 0; i < set->count; i++) flux_host_clearprops(R, set->controls [i]);
		return;
	}
	for (uint32_t i = 0; i < set->count; i++) {
		uint32_t index     = xent_node_index(flux_host_asnode(set->controls [i]));
		bits [index >> 3] |= ( uint8_t ) (1u << (index & 7u));
	}
	flux_host_clearpropsmask(R, bits, nbits);
	free(bits);
}

void flux_host_purgesidecar(FluxHostState *R, XentNodeId root) {
	PurgeSet set = {0};
	purge_subtree_walk(R, &set, root);
	if (set.count) purge_props(R, &set);
	free(set.controls);
}

bool flux_host_live(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	return R && flux_host_nodelive(R, control);
}

uint64_t flux_host_revision(XtkHost const *host) {
	FluxHostState const *R = flux_host_statec(host);
	return R ? R->revision : 0u;
}

XtkCtrl flux_host_sceneroot(XtkHost const *host) {
	FluxHostState const *R = flux_host_statec(host);
	return R ? flux_host_ascontrol(R->root) : XTK_CTRL_INVALID;
}

XtkCtrlId flux_host_controltype(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	if (!R || !flux_host_nodelive(R, control)) return XTK_CTRL_ID_INVALID;
	return flux_host_typesget(R, flux_host_asnode(control));
}

XtkCtrl flux_host_parent(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	if (!R || !flux_host_nodelive(R, control)) return XTK_CTRL_INVALID;
	return flux_host_ascontrol(xent_node_parent(R->ctx, flux_host_asnode(control)));
}

XtkCtrl flux_host_firstchild(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	if (!R || !flux_host_nodelive(R, control)) return XTK_CTRL_INVALID;
	return flux_host_ascontrol(xent_node_first(R->ctx, flux_host_asnode(control)));
}

XtkCtrl flux_host_nextsibling(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	if (!R || !flux_host_nodelive(R, control)) return XTK_CTRL_INVALID;
	return flux_host_ascontrol(xent_node_next(R->ctx, flux_host_asnode(control)));
}

XtkCtrlDesc const *flux_host_descriptor(XtkHost const *host, XtkCtrlId type) {
	XtkCtrlDesc const *d = xtk_catalog_control(type);
	if (d) return d;
	FluxHostState const *R = flux_host_statec(host);
	return R && R->comp ? xtk_comp_desc(R->comp, type) : NULL;
}

bool flux_host_resvalid(XtkHost const *host, XtkResource resource, XtkResourceTypeId type) {
	( void ) host;
	( void ) type;
	return resource != XTK_RESOURCE_INVALID;
}

bool flux_host_resourceretain(XtkHost *host, XtkResource resource, XtkResourceTypeId type) {
	( void ) host;
	( void ) type;
	return resource != XTK_RESOURCE_INVALID;
}

void flux_host_resourcerelease(XtkHost *host, XtkResource resource, XtkResourceTypeId type) {
	( void ) host;
	( void ) resource;
	( void ) type;
}

uint32_t flux_host_invalidation(XtkHost const *host, XtkCtrl control) {
	FluxHostState const *R = flux_host_statec(host);
	if (!R || !flux_host_nodelive(R, control)) return XTK_INVALIDATE_NONE;
	uint32_t index = xent_node_index(flux_host_asnode(control));
	if (index >= R->invalidate_cap) return XTK_INVALIDATE_NONE;
	return R->invalidate [index];
}

uint32_t flux_host_takeinvalid(XtkHost *host) {
	FluxHostState *R = flux_host_state(host);
	if (!R) return XTK_INVALIDATE_NONE;
	uint32_t mask           = R->pending_invalidation;
	R->pending_invalidation = 0u;
	return mask;
}

static XtkHost *create_failed(FluxHostState *R) {
	if (R->store && R->root != XENT_NODE_INVALID) flux_tree_drop(R->store, R->root);
	if (R->store) flux_store_destroy(R->store);
	xtk_comp_destroy(R->comp);
	if (R->ctx) xent_ctx_destroy(R->ctx);
	xtk_alloc_free(R->invalidate);
	xtk_alloc_free(R->types);
	xtk_alloc_free(R);
	return NULL;
}

XtkHost *flux_host_create(void) {
	FluxHostState *R = ( FluxHostState * ) xtk_alloc_zero(1, sizeof(FluxHostState));
	if (!R) return NULL;
	R->comp = xtk_comp_create();
	R->ctx  = xent_ctx_create(NULL);
	if (!R->ctx || !R->comp) return create_failed(R);
	R->store = flux_store_create(64);
	if (!R->store || !flux_store_bind(R->store, R->ctx)) return create_failed(R);
	R->root = flux_factory_createnode(R->ctx, R->store, XENT_NODE_INVALID, FLUX_CONTROL_CONTAINER);
	if (R->root == XENT_NODE_INVALID) return create_failed(R);
	if (!flux_host_typesset(R, R->root, XTK_CTRL_CONTAINER)) return create_failed(R);
	R->owns_tree = true;
	R->host.vt   = &flux_host_vtable;
	R->host.impl = R;
	R->revision  = 1u;
	R->next_sub  = 0u;
	flux_store_sethost(R->store, &R->host);
	XtkCtrlDesc const *root_desc = xtk_catalog_control(XTK_CTRL_CONTAINER);
	if (!root_desc || !flux_host_noteinvalidate(R, flux_host_ascontrol(R->root), root_desc->create_invalidates))
		return create_failed(R);
	return &R->host;
}

XtkHost *flux_host_adopt(XentCtx *ctx, FluxStore *store, XentNodeId root) {
	if (!ctx || !store || root == XENT_NODE_INVALID) return NULL;
	if (!flux_store_ctx(store) && !flux_store_bind(store, ctx)) return NULL;
	FluxHostState *R = ( FluxHostState * ) xtk_alloc_zero(1, sizeof(FluxHostState));
	if (!R) return NULL;
	R->comp = xtk_comp_create();
	if (!R->comp) {
		xtk_alloc_free(R);
		return NULL;
	}
	R->ctx       = ctx;
	R->store     = store;
	R->root      = root;
	R->owns_tree = false;
	if (!flux_host_typesset(R, root, XTK_CTRL_CONTAINER)) {
		xtk_comp_destroy(R->comp);
		xtk_alloc_free(R);
		return NULL;
	}
	R->host.vt   = &flux_host_vtable;
	R->host.impl = R;
	R->revision  = 1u;
	flux_store_sethost(R->store, &R->host);
	return &R->host;
}

void flux_host_bindapp(XtkHost *host, FluxApp *app) {
	FluxHostState *R = flux_host_state(host);
	if (!R) return;
	R->env
	  = app
	    ? (
			FluxControlEnv
		  ) {.app = app, .window = flux_app_window(app), .text = flux_app_text(app), .theme = flux_app_theme(app), .input = flux_app_input(app), .overlay = flux_app_overlay(app)}
	    : (FluxControlEnv) {0};
}

FluxStore *flux_host_store(XtkHost *host) {
	FluxHostState *R = flux_host_state(host);
	return R ? R->store : NULL;
}

XentCtx *flux_host_context(XtkHost *host) {
	FluxHostState *R = flux_host_state(host);
	return R ? R->ctx : NULL;
}

void flux_host_destroy(XtkHost *host) {
	FluxHostState *R = flux_host_state(host);
	if (!R) return;
	for (uint32_t i = 0; i < R->prop_cap; i++)
		if (R->props [i].live) flux_host_valueclear(&R->props [i].value);
	xtk_alloc_free(R->props);
	xtk_alloc_free(R->subs);
	xtk_alloc_free(R->types);
	xtk_alloc_free(R->invalidate);
	xtk_comp_destroy(R->comp);
	if (R->owns_tree) {
		flux_store_destroy(R->store);
		xent_ctx_destroy(R->ctx);
	}
	xtk_alloc_free(R);
}

bool flux_host_registercomp(XtkHost *host, XtkCompType const *type) {
	FluxHostState *R = flux_host_state(host);
	return R && R->comp && xtk_comp_register(R->comp, type);
}

bool flux_host_replacecomp(XtkHost *host, XtkCompType const *type) {
	FluxHostState *R = flux_host_state(host);
	return R && R->comp && xtk_comp_replace(R->comp, type);
}

void flux_host_dropcomp(XtkHost *host, XtkCtrlId id) {
	FluxHostState *R = flux_host_state(host);
	if (R && R->comp) xtk_comp_unregister(R->comp, id);
}

bool flux_host_setproviders(XtkHost *host, XtkProviderDesc const *providers, uint32_t count) {
	FluxHostState *R = flux_host_state(host);
	return R && R->comp && xtk_comp_setproviders(R->comp, providers, count);
}

XtkHostVtable const flux_host_vtable = {
  .abi         = XTK_HOST_ABI_VERSION,
  .preflight   = flux_host_preflight,
  .prepare     = flux_host_prepare,
  .commit      = flux_host_commit,
  .abort       = flux_host_abort,
  .live        = flux_host_live,
  .revision    = flux_host_revision,
  .root        = flux_host_sceneroot,
  .type        = flux_host_controltype,
  .parent      = flux_host_parent,
  .first       = flux_host_firstchild,
  .next        = flux_host_nextsibling,
  .desc        = flux_host_descriptor,
  .prop        = flux_host_property,
  .res_valid   = flux_host_resvalid,
  .res_retain  = flux_host_resourceretain,
  .res_release = flux_host_resourcerelease,
  .dispatch    = flux_host_dispatch,
};
