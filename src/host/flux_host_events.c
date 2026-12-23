#include "flux_host_internal.h"
#include "flux_limit.h"

enum
{
	SUB_COMPACT_MIN = 64,
};

static void sub_link(FluxHostState *R, uint32_t at) {
	SubEntry *s    = &R->subs [at - 1u];
	SubList  *list = &R->sub_lists [xent_node_index(flux_host_asnode(s->target))];
	s->next        = 0u;
	if (list->last) R->subs [list->last - 1u].next = at;
	else list->first = at;
	list->last = at;
}

static void sub_kill(FluxHostState *R, SubEntry *s) {
	s->live = false;
	R->sub_dead++;
}

SubEntry *flux_host_subfind(FluxHostState *R, XtkSubId id) {
	uint32_t lo = 0u, hi = R->sub_count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2u;
		if (R->subs [mid].id < id) lo = mid + 1u;
		else hi = mid;
	}
	return lo < R->sub_count && R->subs [lo].id == id ? &R->subs [lo] : NULL;
}

void flux_host_clearsubs(FluxHostState *R, XtkCtrl control) {
	uint32_t index = xent_node_index(flux_host_asnode(control));
	if (index >= R->sub_lists_cap) return;
	for (uint32_t at = R->sub_lists [index].first; at; at = R->subs [at - 1u].next)
		if (R->subs [at - 1u].live) sub_kill(R, &R->subs [at - 1u]);
	R->sub_lists [index] = (SubList) {0};
}

void flux_host_compactsubs(FluxHostState *R) {
	if (R->sub_pins || R->sub_dead < SUB_COMPACT_MIN || R->sub_dead * 2u < R->sub_count) return;
	uint32_t kept = 0u;
	memset(R->sub_lists, 0, sizeof(*R->sub_lists) * R->sub_lists_cap);
	for (uint32_t i = 0; i < R->sub_count; i++) {
		if (!R->subs [i].live) continue;
		R->subs [kept++] = R->subs [i];
		sub_link(R, kept);
	}
	R->sub_count = kept;
	R->sub_dead  = 0u;
}

void flux_host_rollbacksub(FluxHostState *R, UndoSub const *sub) {
	SubEntry *s = flux_host_subfind(R, sub->id);
	if (!s) return;
	if (sub->kind == SUB_UNDO_CANCEL_ADD) {
		if (s->live) sub_kill(R, s);
		return;
	}
	if (!s->live) R->sub_dead--;
	s->live = true;
}

static bool sub_reserve(FluxHostState *R, XtkCtrl target) {
	uint32_t index = xent_node_index(flux_host_asnode(target));
	if (!flux_host_indexensure(( void ** ) &R->sub_lists, &R->sub_lists_cap, sizeof(*R->sub_lists), index))
		return false;
	if (R->sub_count < R->sub_cap) return true;
	uint32_t  cap = R->sub_cap ? R->sub_cap * 2u : 8u;
	SubEntry *n   = ( SubEntry * ) xtk_alloc_resize(R->subs, sizeof(*n) * cap);
	if (!n) return false;
	R->subs    = n;
	R->sub_cap = cap;
	return true;
}

static XtkSubId sub_append(FluxHostState *R, SubEntry entry) {
	entry.id                 = ++R->next_sub;
	entry.live               = true;
	R->subs [R->sub_count++] = entry;
	sub_link(R, R->sub_count);
	return entry.id;
}

XtkBatchError flux_host_applysubscribe(Prepare *P, XtkBatchSubscribe const *op) {
	bool    ok     = false;
	XtkCtrl target = XTK_CTRL_INVALID;
	if (!flux_host_resolveref(P, op->target, &ok, &target) || !ok || !flux_host_nodelive(P->R, target))
		return XTK_BATCH_ERR_VALIDATION;
	if (op->token >= P->sub_id_count) return XTK_BATCH_ERR_VALIDATION;
	if (!sub_reserve(P->R, target)) return XTK_BATCH_ERR_OOM;

	Undo undo = {
	  .kind = UNDO_SUB, .u.sub = {.id = P->R->next_sub + 1u, .kind = SUB_UNDO_CANCEL_ADD}
    };
	if (!flux_host_undopush(P, undo)) return XTK_BATCH_ERR_OOM;
	SubEntry entry = {.target = target, .event = op->event, .phases = op->phases, .fn = op->fn, .userdata = op->arg};
	P->sub_ids [op->token] = sub_append(P->R, entry);
	return XTK_BATCH_OK;
}

XtkBatchError flux_host_applyunsubscribe(Prepare *P, XtkSubId id) {
	SubEntry *s = flux_host_subfind(P->R, id);
	if (!s || !s->live) return XTK_BATCH_ERR_VALIDATION;
	Undo undo = {
	  .kind = UNDO_SUB, .u.sub = {.id = id, .kind = SUB_UNDO_RESTORE}
    };
	if (!flux_host_undopush(P, undo)) return XTK_BATCH_ERR_OOM;
	sub_kill(P->R, s);
	return XTK_BATCH_OK;
}

static uint32_t phase_mask_bit(XtkEventPhase phase) {
	if (phase == XTK_EVENT_PHASE_CAPTURE) return XTK_EVENT_PHASE_MASK_CAPTURE;
	if (phase == XTK_EVENT_PHASE_BUBBLE) return XTK_EVENT_PHASE_MASK_BUBBLE;
	return XTK_EVENT_PHASE_MASK_TARGET;
}

static bool sub_matches(SubEntry const *s, XtkEvent const *event) {
	if (!s->live || s->target != event->current_target || s->event != event->id) return false;
	return (s->phases & phase_mask_bit(event->phase)) != 0u;
}

uint32_t flux_host_dispatchat(FluxHostState *R, XtkEvent *event) {
	uint32_t flags = XTK_EVENT_CONTINUE;
	if (R->comp) {
		flags |= xtk_comp_dispatch(R->comp, &R->host, R->ctx, event->current_target, event);
		if (flags & XTK_EVENT_STOP_IMMEDIATE) return flags;
	}
	uint32_t index = xent_node_index(flux_host_asnode(event->current_target));
	if (index >= R->sub_lists_cap) return flags;
	R->sub_pins++;
	for (uint32_t at = R->sub_lists [index].first; at; at = R->subs [at - 1u].next) {
		SubEntry s = R->subs [at - 1u];
		if (!s.fn || !sub_matches(&s, event)) continue;
		uint32_t d  = s.fn(s.userdata, event);
		flags      |= d;
		if (d & XTK_EVENT_STOP_IMMEDIATE) break;
	}
	R->sub_pins--;
	flux_host_compactsubs(R);
	return flags;
}

uint32_t flux_host_dispatch(XtkHost *host, XtkEvent const *event) {
	FluxHostState *R = flux_host_state(host);
	if (!R || !event) return XTK_EVENT_CONTINUE;
	XtkEvent copy = *event;
	return flux_host_dispatchat(R, &copy);
}

static uint32_t ancestor_chain(FluxHostState *R, XtkCtrl target, XtkCtrl *out, uint32_t cap) {
	uint32_t count  = 0u;
	XtkCtrl  cursor = flux_host_parent(&R->host, target);
	while (cursor != XTK_CTRL_INVALID && count < cap) {
		out [count++] = cursor;
		cursor        = flux_host_parent(&R->host, cursor);
	}
	if (cursor != XTK_CTRL_INVALID && count == cap) flux_limit_exceeded(FLUX_LIMIT_EVENT_CHAIN);
	return count;
}

static uint32_t route_capture(FluxHostState *R, XtkEvent *event, XtkCtrl const *chain, uint32_t depth) {
	uint32_t flags = XTK_EVENT_CONTINUE;
	event->phase   = XTK_EVENT_PHASE_CAPTURE;
	for (uint32_t i = depth; i > 0u;) {
		event->current_target  = chain [--i];
		flags                 |= flux_host_dispatchat(R, event);
		if (flags & (XTK_EVENT_STOP_PROPAGATION | XTK_EVENT_STOP_IMMEDIATE)) break;
	}
	return flags;
}

static uint32_t route_bubble(FluxHostState *R, XtkEvent *event, XtkCtrl const *chain, uint32_t depth) {
	uint32_t flags = XTK_EVENT_CONTINUE;
	event->phase   = XTK_EVENT_PHASE_BUBBLE;
	for (uint32_t i = 0; i < depth; i++) {
		event->current_target  = chain [i];
		flags                 |= flux_host_dispatchat(R, event);
		if (flags & (XTK_EVENT_STOP_PROPAGATION | XTK_EVENT_STOP_IMMEDIATE)) break;
	}
	return flags;
}

static uint32_t route_target(FluxHostState *R, XtkEvent *event) {
	event->phase          = XTK_EVENT_PHASE_TARGET;
	event->current_target = event->target;
	return flux_host_dispatchat(R, event);
}

uint32_t flux_host_route(XtkHost *host, XtkEvent *event) {
	FluxHostState *R = flux_host_state(host);
	if (!R || !event || !flux_host_live(host, event->target)) return XTK_EVENT_CONTINUE;
	XtkEventDesc const *desc    = xtk_catalog_event(event->id);
	XtkEventRouting     routing = desc ? desc->routing : XTK_EVENT_ROUTE_TARGET;
	XtkCtrl             chain [64];
	uint32_t            depth = ancestor_chain(R, event->target, chain, 64u);
	uint32_t            flags = XTK_EVENT_CONTINUE;
	event->scene_revision     = R->revision;
	if (event->source == XTK_CTRL_INVALID) event->source = event->target;
	flux_host_markuser(R, event);
	if (routing == XTK_EVENT_ROUTE_CAPTURE_BUBBLE) {
		flags |= route_capture(R, event, chain, depth);
		if (flags & (XTK_EVENT_STOP_PROPAGATION | XTK_EVENT_STOP_IMMEDIATE)) return flags;
	}
	flags |= route_target(R, event);
	if (flags & (XTK_EVENT_STOP_PROPAGATION | XTK_EVENT_STOP_IMMEDIATE)) return flags;
	if (routing == XTK_EVENT_ROUTE_BUBBLE || routing == XTK_EVENT_ROUTE_CAPTURE_BUBBLE)
		flags |= route_bubble(R, event, chain, depth);
	return flags;
}

XtkSubId
flux_host_subscribe(XtkHost *host, XtkCtrl target, XtkEventId event, uint32_t phases, XtkEventFn fn, void *userdata) {
	FluxHostState *R = flux_host_state(host);
	if (!R || !flux_host_nodelive(R, target) || !xtk_event_phasesvalid(phases)) return XTK_SUBSCRIPTION_INVALID;
	if (!sub_reserve(R, target)) return XTK_SUBSCRIPTION_INVALID;
	return sub_append(
	  R, (SubEntry) {.target = target, .event = event, .phases = phases, .fn = fn, .userdata = userdata}
	);
}

void flux_host_unsubscribe(XtkHost *host, XtkSubId id) {
	FluxHostState *R = flux_host_state(host);
	if (!R || id == XTK_SUBSCRIPTION_INVALID) return;
	SubEntry *s = flux_host_subfind(R, id);
	if (!s || !s->live) return;
	sub_kill(R, s);
	flux_host_compactsubs(R);
}
