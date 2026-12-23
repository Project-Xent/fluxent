#include "fluxent/flux_node_store.h"
#include "store/flux_node_rec.h"
#include "controls/flux_module.h"
#include "runtime/flux_str.h"
#include "a11y/flux_uia_app.h"
#include "motion/flux_motion_internal.h"
#include "controls/flux_field.h"

#include <stdlib.h>
#include <string.h>

#define FLUX_NS_EMPTY    0
#define FLUX_NS_OCCUPIED 1
#define FLUX_NS_DELETED  2

typedef struct FluxNodeSlot {
	uint8_t      tag;
	XentNodeId   key;
	FluxNodeRec *rec;
} FluxNodeSlot;

struct FluxStore {
	FluxNodeSlot            *slots;
	uint32_t                 capacity;
	uint32_t                 count;
	uint32_t                 tombstones;
	XentCtx                 *ctx;
	XentObsId                observer;
	FluxNodeRemovedFn        removed_fn;
	void                    *removed_userdata;
	XtkHost                 *host;
	struct FluxInput        *input;
	XentNodeId              *lifted;
	uint32_t                 nlifted;
	uint32_t                 lifted_cap;
	XentNodeId              *frame_nodes;
	uint32_t                 nframe;
	uint32_t                 frame_cap;
	XentNodeId              *field_nodes;
	uint32_t                 nfield;
	uint32_t                 field_cap;
	FluxUiaNote             *notes;
	uint32_t                 nnotes;
	uint32_t                 notes_cap;
	FluxUiaDirtyItem        *uia_dirty;
	uint32_t                 uia_dirty_cap;
	uint32_t                 uia_dirty_count;
	bool                     uia_dirty_all;
	struct FluxMotionSystem *motion;
};

static uint32_t ns_hash(XentNodeId id, uint32_t cap) {
	uint64_t h  = id;
	h          ^= h >> 33;
	h          *= 0xff51afd7ed558ccdull;
	h          ^= h >> 33;
	return ( uint32_t ) h & (cap - 1);
}

static bool ns_needs_grow(FluxStore const *store) {
	return (store->count + store->tombstones) * 4 >= store->capacity * 3;
}

static bool ns_needs_rehash(FluxStore const *store) {
	return store->tombstones > store->count && store->tombstones > 16;
}

static void ns_probe_next(uint32_t *idx, uint32_t *step, uint32_t cap) {
	(*step)++;
	*idx = (*idx + *step) & (cap - 1);
}

static void ns_insert_rehashed_slot(FluxNodeSlot *slots, uint32_t cap, FluxNodeSlot const *src) {
	uint32_t idx  = ns_hash(src->key, cap);
	uint32_t step = 0;
	while (slots [idx].tag != FLUX_NS_EMPTY) ns_probe_next(&idx, &step, cap);

	slots [idx] = *src;
}

static bool ns_rehash(FluxStore *store, uint32_t new_cap) {
	if (new_cap < 64) new_cap = 64;

	FluxNodeSlot *new_slots = ( FluxNodeSlot * ) calloc(new_cap, sizeof(FluxNodeSlot));
	if (!new_slots) return false;

	for (uint32_t i = 0; i < store->capacity; i++)
		if (store->slots [i].tag == FLUX_NS_OCCUPIED) ns_insert_rehashed_slot(new_slots, new_cap, &store->slots [i]);

	free(store->slots);
	store->slots      = new_slots;
	store->capacity   = new_cap;
	store->tombstones = 0;
	return true;
}

static bool ns_grow(FluxStore *store) { return ns_rehash(store, store->capacity * 2); }

static bool ns_prepare_insert(FluxStore *store) {
	if (ns_needs_grow(store)) return ns_grow(store);
	if (ns_needs_rehash(store)) return ns_rehash(store, store->capacity);
	return true;
}

static void node_data_clear_display_list(FluxNodeRec *d) {
	if (!d) return;
	if (d->display_list_owned && d->display_list) xent_dl_free(( XentDl * ) d->display_list);
	d->display_list       = NULL;
	d->display_list_owned = false;
	d->dl_hash            = 0u;
	d->dl_w               = 0.0f;
	d->dl_h               = 0.0f;
	d->dl_dynamic         = 0u;
}

static void node_data_destroy_component(FluxNodeRec *d) {
	if (!d) return;

	flux_str_free(d->tooltip_text);
	flux_str_free(d->drag_text);
	flux_str_free(d->drag_files);
	flux_uia_propsfree(d->a11y);
	d->a11y         = NULL;
	d->tooltip_text = NULL;
	d->drag_text    = NULL;
	d->drag_files   = NULL;
	node_data_clear_display_list(d);
	if (d->motion) {
		flux_motion_statefree(d->motion);
		d->motion = NULL;
	}
	flux_field_free(d->field);
	d->field = NULL;

	if (!d->component_data) return;

	if (d->destroy_component_data) d->destroy_component_data(d->component_data);

	d->component_data         = NULL;
	d->destroy_component_data = NULL;
	d->component_type         = FLUX_CONTROL_CONTAINER;
}

static void node_rec_free(FluxNodeRec *rec) {
	node_data_destroy_component(rec);
	free(rec);
}

static FluxNodeSlot *ns_find(FluxStore *store, XentNodeId id) {
	uint32_t idx  = ns_hash(id, store->capacity);
	uint32_t step = 0;
	for (;;) {
		FluxNodeSlot *s = &store->slots [idx];
		if (s->tag == FLUX_NS_EMPTY) return NULL;
		if (s->tag == FLUX_NS_OCCUPIED && s->key == id) return s;
		ns_probe_next(&idx, &step, store->capacity);
	}
}

static void node_data_init(FluxNodeRec *d, XentNodeId id) {
	memset(d, 0, sizeof(*d));
	d->node_id         = id;
	d->visuals.opacity = 1.0f;
	d->render_scale    = 1.0f;
	d->render_scale_x  = 1.0f;
	d->render_scale_y  = 1.0f;
	d->render_opacity  = 1.0f;
	d->render_pivot_x  = 0.5f;
	d->render_pivot_y  = 0.5f;
	d->motion_opacity  = 1.0f;
	d->state.visible   = 1;
	d->component_type  = FLUX_CONTROL_CONTAINER;
}

static FluxNodeSlot *ns_find_insert_slot(FluxStore *store, XentNodeId id, bool *was_tombstone) {
	uint32_t      idx        = ns_hash(id, store->capacity);
	uint32_t      step       = 0;
	FluxNodeSlot *first_dead = NULL;
	for (;;) {
		FluxNodeSlot *s = &store->slots [idx];
		if (s->tag == FLUX_NS_DELETED && !first_dead) first_dead = s;
		if (s->tag == FLUX_NS_EMPTY) {
			FluxNodeSlot *dst = first_dead ? first_dead : s;
			*was_tombstone    = dst->tag == FLUX_NS_DELETED;
			return dst;
		}
		ns_probe_next(&idx, &step, store->capacity);
	}
}

static FluxNodeRec *ns_occupy_slot(FluxStore *store, FluxNodeSlot *slot, XentNodeId id, bool was_tombstone) {
	FluxNodeRec *rec = ( FluxNodeRec * ) malloc(sizeof(*rec));
	if (!rec) return NULL;
	node_data_init(rec, id);
	*slot = (FluxNodeSlot) {.tag = FLUX_NS_OCCUPIED, .key = id, .rec = rec};
	store->count++;
	if (was_tombstone) store->tombstones--;
	return rec;
}

FluxStore *flux_store_create(uint32_t initial_capacity) {
	FluxStore *store = ( FluxStore * ) calloc(1, sizeof(*store));
	if (!store) return NULL;

	uint32_t cap = 64;
	while (cap < initial_capacity) cap *= 2;

	store->slots = ( FluxNodeSlot * ) calloc(cap, sizeof(FluxNodeSlot));
	if (!store->slots) {
		free(store);
		return NULL;
	}
	store->capacity = cap;
	return store;
}

void flux_store_destroy(FluxStore *store) {
	if (!store) return;
	if (store->motion) {
		flux_motion_systemdestroy(store->motion);
		store->motion = NULL;
	}
	if (store->ctx && store->observer != XENT_NODE_OBSERVER_INVALID) xent_node_delobs(store->ctx, store->observer);
	for (uint32_t i = 0; i < store->capacity; i++)
		if (store->slots [i].tag == FLUX_NS_OCCUPIED) flux_store_del(store, store->slots [i].key);
	free(store->slots);
	free(store->lifted);
	free(store->frame_nodes);
	free(store->field_nodes);
	flux_store_clearnotes(store);
	free(store->notes);
	free(store->uia_dirty);
	free(store);
}

FluxNodeRec *flux_store_find(FluxStore *store, XentNodeId id) {
	if (!store || id == XENT_NODE_INVALID) return NULL;
	FluxNodeSlot *s = ns_find(store, id);
	return s ? s->rec : NULL;
}

FluxNodeRec *flux_store_ensure(FluxStore *store, XentNodeId id) {
	if (!store || id == XENT_NODE_INVALID) return NULL;
	if (!store->ctx || !xent_node_valid(store->ctx, id)) return NULL;

	FluxNodeSlot *existing = ns_find(store, id);
	if (existing) return existing->rec;
	if (!ns_prepare_insert(store)) return NULL;

	bool          was_tombstone = false;
	FluxNodeSlot *slot          = ns_find_insert_slot(store, id, &was_tombstone);
	return ns_occupy_slot(store, slot, id, was_tombstone);
}

static int id_list_index(XentNodeId const *list, uint32_t count, XentNodeId node) {
	for (uint32_t i = 0; i < count; i++)
		if (list [i] == node) return ( int ) i;
	return -1;
}

static bool id_list_set(XentNodeId **list, uint32_t *count, uint32_t *cap, XentNodeId node, bool present) {
	int i = id_list_index(*list, *count, node);
	if (present) {
		if (i >= 0) return true;
		if (*count == *cap) {
			uint32_t    next_cap = *cap ? *cap * 2u : 4u;
			XentNodeId *items    = ( XentNodeId * ) realloc(*list, sizeof(*items) * next_cap);
			if (!items) return false;
			*list = items;
			*cap  = next_cap;
		}
		(*list) [(*count)++] = node;
		return true;
	}
	if (i < 0) return true;
	memmove(&(*list) [i], &(*list) [i + 1], sizeof(XentNodeId) * (*count - ( uint32_t ) i - 1u));
	(*count)--;
	return true;
}

void flux_store_del(FluxStore *store, XentNodeId id) {
	if (!store || id == XENT_NODE_INVALID) return;
	FluxNodeSlot *s = ns_find(store, id);
	if (!s) return;
	flux_node_lift(store, id, false);
	( void ) id_list_set(&store->frame_nodes, &store->nframe, &store->frame_cap, id, false);
	( void ) id_list_set(&store->field_nodes, &store->nfield, &store->field_cap, id, false);
	node_rec_free(s->rec);
	/* Component destructors can insert or remove other nodes, which may rehash the table. */
	s  = ns_find(store, id);
	*s = (FluxNodeSlot) {.tag = FLUX_NS_DELETED};
	store->count--;
	store->tombstones++;
}

uint32_t flux_store_n(FluxStore const *store) { return store ? store->count : 0; }

bool     flux_node_lift(FluxStore *store, XentNodeId node, bool lifted) {
	if (!store || node == XENT_NODE_INVALID) return false;
	return id_list_set(&store->lifted, &store->nlifted, &store->lifted_cap, node, lifted);
}

bool flux_node_lifted(FluxStore const *store, XentNodeId node) {
	return store && store->nlifted && id_list_index(store->lifted, store->nlifted, node) >= 0;
}

uint32_t   flux_store_nlifted(FluxStore const *store) { return store ? store->nlifted : 0; }

XentNodeId flux_store_lifted(FluxStore const *store, uint32_t i) {
	return store && i < store->nlifted ? store->lifted [i] : XENT_NODE_INVALID;
}

void flux_store_trackframe(FluxStore *store, XentNodeId node, FluxControlType type) {
	if (!store || node == XENT_NODE_INVALID) return;
	FluxControlModule const *m         = flux_module_get(type);
	bool                     has_frame = (m && m->tree && m->tree->frame != NULL) || type == FLUX_CONTROL_FRAME;
	( void ) id_list_set(&store->frame_nodes, &store->nframe, &store->frame_cap, node, has_frame);
}

uint32_t flux_store_nframe(FluxStore const *store) { return store ? store->nframe : 0u; }

void     flux_store_trackfield(FluxStore *store, XentNodeId node, bool on) {
	if (store && node != XENT_NODE_INVALID)
		( void ) id_list_set(&store->field_nodes, &store->nfield, &store->field_cap, node, on);
}

uint32_t   flux_store_nfield(FluxStore const *store) { return store ? store->nfield : 0u; }

XentNodeId flux_store_field(FluxStore const *store, uint32_t i) {
	return store && i < store->nfield ? store->field_nodes [i] : XENT_NODE_INVALID;
}

XentNodeId flux_store_frame(FluxStore const *store, uint32_t i) {
	return store && i < store->nframe ? store->frame_nodes [i] : XENT_NODE_INVALID;
}

void flux_store_setmotion(FluxStore *store, struct FluxMotionSystem *motion) {
	if (store) store->motion = motion;
}

struct FluxMotionSystem *flux_store_motion(FluxStore const *store) { return store ? store->motion : NULL; }

static void              ns_on_node_lifecycle(XentCtx *ctx, XentNodeEvent const *lifecycle, void *userdata) {
	FluxStore *store = ( FluxStore * ) userdata;
	switch (lifecycle->event) {
	case XENT_NODE_EVENT_DESTROY :
		flux_uia_markdirty(store, lifecycle->node, FLUX_UIA_DIRTY_TREE);
		flux_uia_markdirty(store, lifecycle->old_parent, FLUX_UIA_DIRTY_TREE);
		if (store->removed_fn) store->removed_fn(store->removed_userdata, lifecycle->node);
		flux_store_del(store, lifecycle->node);
		break;
	case XENT_NODE_EVENT_REPARENT :
		flux_uia_markdirty(store, lifecycle->node, FLUX_UIA_DIRTY_TREE);
		flux_uia_markdirty(store, lifecycle->old_parent, FLUX_UIA_DIRTY_TREE);
		flux_uia_markdirty(store, lifecycle->new_parent, FLUX_UIA_DIRTY_TREE);
		break;
	case XENT_NODE_EVENT_COLLAPSED :
		flux_uia_markdirty(store, lifecycle->node, FLUX_UIA_DIRTY_TREE);
		flux_uia_markdirty(store, xent_node_parent(ctx, lifecycle->node), FLUX_UIA_DIRTY_TREE);
		break;
	}
}

static void node_store_unbind_context(FluxStore *store) {
	if (!store->ctx) return;
	if (store->observer != XENT_NODE_OBSERVER_INVALID) xent_node_delobs(store->ctx, store->observer);
	store->ctx      = NULL;
	store->observer = XENT_NODE_OBSERVER_INVALID;
}

bool flux_store_bind(FluxStore *store, XentCtx *ctx) {
	if (!store) return false;
	if (store->ctx == ctx) return !ctx || store->observer != XENT_NODE_OBSERVER_INVALID;

	node_store_unbind_context(store);
	if (!ctx) return true;

	XentNodeObs observer = {.notify = ns_on_node_lifecycle, .userdata = store};
	XentObsId   id       = xent_node_addobs(ctx, &observer);
	if (id == XENT_NODE_OBSERVER_INVALID) return false;

	store->ctx      = ctx;
	store->observer = id;
	return true;
}

void flux_store_ondel(FluxStore *store, FluxNodeRemovedFn fn, void *userdata) {
	if (!store) return;
	store->removed_fn       = fn;
	store->removed_userdata = userdata;
}

void flux_store_sethost(FluxStore *store, XtkHost *host) {
	if (!store) return;
	store->host = host;
}

XtkHost *flux_store_host(FluxStore const *store) { return store ? store->host : NULL; }

void     flux_store_setinput(FluxStore *store, struct FluxInput *input) {
	if (store) store->input = input;
}

struct FluxInput *flux_store_input(FluxStore const *store) { return store ? store->input : NULL; }

void              flux_tree_drop(FluxStore *store, XentNodeId node) {
	XentCtx *ctx = flux_store_ctx(store);
	if (!ctx || node == XENT_NODE_INVALID) return;
	xent_node_destroy(ctx, node);
}

XentCtx *flux_store_ctx(FluxStore const *store) { return store ? store->ctx : NULL; }

void     flux_node_setdl(FluxStore *store, XentNodeId node, XentDl const *list) {
	FluxNodeRec *nd = flux_store_ensure(store, node);
	if (!nd) return;
	node_data_clear_display_list(nd);
	nd->display_list       = list;
	nd->display_list_owned = false;
}

void flux_node_adoptdl(FluxStore *store, XentNodeId node, XentDl *list) {
	FluxNodeRec *nd = flux_store_ensure(store, node);
	if (!nd) {
		xent_dl_free(list);
		return;
	}
	node_data_clear_display_list(nd);
	nd->display_list       = list;
	nd->display_list_owned = list != NULL;
}

XentDl const *flux_node_dl(FluxStore const *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(( FluxStore * ) store, node);
	return nd ? nd->display_list : NULL;
}

#define FLUX_UIA_NOTE_LIMIT 256u

static FluxUiaNote *note_push(FluxStore *store) {
	if (!store || store->nnotes >= FLUX_UIA_NOTE_LIMIT) return NULL;
	if (store->nnotes == store->notes_cap) {
		uint32_t     cap   = store->notes_cap ? store->notes_cap * 2u : 8u;
		FluxUiaNote *items = ( FluxUiaNote * ) realloc(store->notes, sizeof(*items) * cap);
		if (!items) return NULL;
		store->notes     = items;
		store->notes_cap = cap;
	}
	FluxUiaNote *n = &store->notes [store->nnotes++];
	*n             = (FluxUiaNote) {0};
	return n;
}

void flux_uia_note(FluxStore *store, XentNodeId node, int sub, int event) {
	FluxUiaNote *n = node != XENT_NODE_INVALID ? note_push(store) : NULL;
	if (node != XENT_NODE_INVALID) flux_uia_markdirty(store, node, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
	if (!n) return;
	n->node  = node;
	n->sub   = sub;
	n->event = event;
}

void flux_uia_retargetnotes(FluxStore *store, XentNodeId from, XentNodeId to) {
	if (!store || from == XENT_NODE_INVALID || to == XENT_NODE_INVALID) return;
	for (uint32_t i = 0; i < store->nnotes; i++)
		if (store->notes [i].node == from) store->notes [i].node = to;
}

void flux_uia_noteprop(FluxStore *store, XentNodeId node, int property, double old_v, double new_v) {
	FluxUiaNote *n = node != XENT_NODE_INVALID ? note_push(store) : NULL;
	if (node != XENT_NODE_INVALID) flux_uia_markdirty(store, node, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
	if (!n) return;
	*n = (FluxUiaNote) {.node = node, .sub = -1, .event = -property, .old_v = old_v, .new_v = new_v};
}

void flux_uia_notify(
  FluxStore *store, XentNodeId node, int kind, int processing, char const *text, char const *activity
) {
	FluxUiaNote *n = node != XENT_NODE_INVALID ? note_push(store) : NULL;
	if (!n) return;
	*n = (FluxUiaNote) {node, -1, 20035, kind, processing, flux_str_dup(text ? text : ""), flux_str_dup(activity)};
}

static uint32_t uia_dirty_slot_find(FluxUiaDirtyItem const *items, uint32_t cap, XentNodeId node) {
	uint32_t idx  = ns_hash(node, cap);
	uint32_t step = 0u;
	while (items [idx].node != XENT_NODE_INVALID && items [idx].node != node) ns_probe_next(&idx, &step, cap);
	return idx;
}

static bool uia_dirty_grow(FluxStore *store) {
	uint32_t          cap   = store->uia_dirty_cap ? store->uia_dirty_cap * 2u : 64u;
	FluxUiaDirtyItem *items = ( FluxUiaDirtyItem * ) calloc(cap, sizeof(*items));
	if (!items) {
		store->uia_dirty_all = true;
		return false;
	}
	for (uint32_t i = 0u; i < store->uia_dirty_cap; i++) {
		XentNodeId id = store->uia_dirty [i].node;
		if (id == XENT_NODE_INVALID) continue;
		items [uia_dirty_slot_find(items, cap, id)] = store->uia_dirty [i];
	}
	free(store->uia_dirty);
	store->uia_dirty     = items;
	store->uia_dirty_cap = cap;
	return true;
}

void flux_uia_markdirty(FluxStore *store, XentNodeId node, uint8_t flags) {
	if (!store || node == XENT_NODE_INVALID || !flags || store->uia_dirty_all) return;
	if ((store->uia_dirty_count + 1u) * 2u > store->uia_dirty_cap && !uia_dirty_grow(store)) return;
	uint32_t idx = uia_dirty_slot_find(store->uia_dirty, store->uia_dirty_cap, node);
	if (store->uia_dirty [idx].node == XENT_NODE_INVALID) {
		store->uia_dirty [idx].node = node;
		store->uia_dirty_count++;
	}
	store->uia_dirty [idx].flags |= flags;
}

void flux_uia_markalldirty(FluxStore *store) {
	if (store) store->uia_dirty_all = true;
}

void flux_uia_cleardirty(FluxStore *store) {
	if (!store) return;
	if (store->uia_dirty && store->uia_dirty_count > 0u)
		memset(store->uia_dirty, 0, sizeof(FluxUiaDirtyItem) * store->uia_dirty_cap);
	store->uia_dirty_count = 0u;
	store->uia_dirty_all   = false;
}

static bool uia_dirty_reserve(FluxUiaDirtyItem **out_buf, uint32_t *out_cap, uint32_t need) {
	if (*out_cap >= need) return true;
	uint32_t          ncap = need < 64u ? 64u : need;
	FluxUiaDirtyItem *next = ( FluxUiaDirtyItem * ) realloc(*out_buf, sizeof(*next) * ncap);
	if (!next) return false;
	*out_buf = next;
	*out_cap = ncap;
	return true;
}

uint32_t flux_uia_draindirty(FluxStore *store, FluxUiaDirtyItem **out_buf, uint32_t *out_cap, bool *out_all) {
	if (!store || !out_all) return 0u;
	*out_all = store->uia_dirty_all;
	if (store->uia_dirty_all || store->uia_dirty_count == 0u || !out_buf || !out_cap) {
		flux_uia_cleardirty(store);
		return 0u;
	}
	if (!uia_dirty_reserve(out_buf, out_cap, store->uia_dirty_count)) {
		flux_uia_cleardirty(store);
		*out_all = true;
		return 0u;
	}
	uint32_t n = 0u;
	for (uint32_t i = 0u; i < store->uia_dirty_cap; i++)
		if (store->uia_dirty [i].node != XENT_NODE_INVALID) (*out_buf) [n++] = store->uia_dirty [i];
	flux_uia_cleardirty(store);
	return n;
}

uint32_t           flux_store_nnotes(FluxStore const *store) { return store ? store->nnotes : 0u; }

FluxUiaNote const *flux_store_note(FluxStore const *store, uint32_t i) {
	return store && i < store->nnotes ? &store->notes [i] : NULL;
}

void flux_store_clearnotes(FluxStore *store) {
	if (!store) return;
	for (uint32_t i = 0; i < store->nnotes; i++) {
		free(store->notes [i].text);
		free(store->notes [i].activity);
	}
	store->nnotes = 0u;
}
