#ifndef FLUX_HOST_INTERNAL_H
#define FLUX_HOST_INTERNAL_H

#include <xtk/xtk_batch.h>
#include <xtk/xtk_catalog.h>
#include <xtk/xtk_alloc.h>
#include <xtk/xtk_comp_rt.h>
#include <xtk/xtk_host.h>

#include "fluxent/flux_node_store.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_control_build.h"
#include "fluxent/flux_host.h"

#include <string.h>
#include <xent/xent.h>

typedef struct PropEntry {
	XtkCtrl        control;
	XtkPropertyId  id;
	XtkValue       value;
	XtkChangeStamp change;
	uint64_t       user_revision;
	uint8_t        slot_state;
	bool           live;
} PropEntry;

typedef struct SubEntry {
	XtkSubId   id;
	XtkCtrl    target;
	XtkEventId event;
	uint32_t   phases;
	XtkEventFn fn;
	void      *userdata;
	uint32_t   next;
	bool       live;
} SubEntry;

typedef struct SubList {
	uint32_t first;
	uint32_t last;
} SubList;

typedef struct FluxHostState {
	XtkHost        host;
	XentCtx       *ctx;
	FluxStore     *store;
	XentNodeId     root;
	bool           owns_tree;
	uint64_t       revision;
	uint64_t       user_revision;
	XtkCtrlId     *types;
	uint32_t       types_cap;
	uint32_t      *invalidate;
	uint32_t       invalidate_cap;
	uint32_t       pending_invalidation;
	PropEntry     *props;
	uint32_t       prop_count;
	uint32_t       prop_used;
	uint32_t       prop_cap;
	SubEntry      *subs;
	uint32_t       sub_count;
	uint32_t       sub_cap;
	uint32_t       sub_dead;
	uint32_t       sub_pins;
	SubList       *sub_lists;
	uint32_t       sub_lists_cap;
	uint64_t       next_sub;
	XtkCompRt     *comp;
	FluxControlEnv env;
} FluxHostState;

typedef enum UndoKind
{
	UNDO_CREATE = 1,
	UNDO_PROP,
	UNDO_TOPO,
	UNDO_SUB,
} UndoKind;

typedef enum SubUndoKind
{
	SUB_UNDO_CANCEL_ADD = 0,
	SUB_UNDO_RESTORE,
} SubUndoKind;

typedef struct UndoTopo {
	XentNodeId child;
	XentNodeId old_parent;
	XentNodeId old_next;
} UndoTopo;

typedef struct UndoProp {
	XtkCtrl        control;
	XtkPropertyId  id;
	XtkValue       old_value;
	XtkChangeStamp old_change;
	bool           had_value;
} UndoProp;

typedef struct UndoSub {
	XtkSubId    id;
	SubUndoKind kind;
} UndoSub;

typedef struct Undo {
	UndoKind kind;

	union
	{
		XentNodeId created;
		UndoProp   prop;
		UndoTopo   topo;
		UndoSub    sub;
	} u;
} Undo;

typedef struct PendingInvalidation {
	XtkCtrl  control;
	uint32_t mask;
} PendingInvalidation;

enum
{
	FLUX_HOST_INLINE_INVALIDATIONS = 8,
};

typedef struct Prepare {
	FluxHostState       *R;
	XtkBatch            *batch;
	XtkCtrl             *locals;
	uint32_t             local_count;
	Undo                *undos;
	uint32_t             undo_count;
	uint32_t             undo_cap;
	XentNodeId          *deferred_destroy;
	uint32_t             destroy_count;
	uint32_t             destroy_cap;
	bool                *destroy_marks;
	uint32_t             destroy_marks_cap;
	XtkSubId            *sub_ids;
	uint32_t             sub_id_count;
	PendingInvalidation *invalidations;
	uint32_t             invalidation_count;
	uint32_t             invalidation_cap;
	PendingInvalidation  invalidation_inline [FLUX_HOST_INLINE_INVALIDATIONS];
} Prepare;

static XentNodeId inline flux_host_asnode(XtkCtrl c) { return ( XentNodeId ) c; }

static XtkCtrl inline flux_host_ascontrol(XentNodeId n) { return ( XtkCtrl ) n; }

static FluxHostState inline *flux_host_state(XtkHost *host) { return host ? ( FluxHostState * ) host->impl : NULL; }

static FluxHostState const inline *flux_host_statec(XtkHost const *host) {
	return host ? ( FluxHostState const * ) host->impl : NULL;
}

static bool inline flux_host_nodelive(FluxHostState const *R, XtkCtrl control) {
	if (control == XTK_CTRL_INVALID) return false;
	XentNodeId node = flux_host_asnode(control);
	if (!xent_node_valid(R->ctx, node)) return false;
	FluxNodeRec const *nd = flux_store_find(R->store, node);
	return !nd || !nd->retiring;
}

void             flux_host_valueclear(XtkValue *v);
bool             flux_host_valueclone(XtkValue *dst, XtkValue const *src);
PropEntry       *flux_host_propfind(FluxHostState *R, XtkCtrl control, XtkPropertyId id);
PropEntry const *flux_host_propfindc(FluxHostState const *R, XtkCtrl control, XtkPropertyId id);
bool             flux_host_staleecho(FluxHostState const *R, XtkCtrl control, XtkPropPatch const *patch);
void             flux_host_markuser(FluxHostState *R, XtkEvent *event);
PropEntry       *flux_host_propput(FluxHostState *R, XtkCtrl control, XtkPropertyId id);
void             flux_host_sweepprops(FluxHostState *R);
XtkBatchError    flux_host_applyprop(Prepare *P, XtkCtrl control, XtkPropPatch const *patch);
void             flux_host_rollbackprop(FluxHostState *R, UndoProp *prop);
bool             flux_host_valueview(XtkValue const *v, XtkValueView *out);
bool             flux_host_canproject(XtkCtrlId type, XtkPropPatch const *patch);
bool             flux_host_applynative(FluxHostState *R, XtkCtrl control, XtkPropPatch const *patch);

void             flux_host_clearsubs(FluxHostState *R, XtkCtrl control);
SubEntry        *flux_host_subfind(FluxHostState *R, XtkSubId id);
void             flux_host_compactsubs(FluxHostState *R);
XtkBatchError    flux_host_applysubscribe(Prepare *P, XtkBatchSubscribe const *op);
XtkBatchError    flux_host_applyunsubscribe(Prepare *P, XtkSubId id);
void             flux_host_rollbacksub(FluxHostState *R, UndoSub const *sub);
uint32_t         flux_host_dispatchat(FluxHostState *R, XtkEvent *event);

bool             flux_host_indexensure(void **items, uint32_t *cap, size_t size, uint32_t index);
bool             flux_host_typesset(FluxHostState *R, XentNodeId node, XtkCtrlId type);
XtkCtrlId        flux_host_typesget(FluxHostState const *R, XentNodeId node);
XentNodeId       flux_combo_focuseditor(FluxStore *store, XentNodeId id);
XentNodeId       flux_suggest_focustextbox(FluxStore *store, XentNodeId id);
XentNodeId       flux_expander_focusheader(FluxStore *store, XentNodeId id);
bool             flux_host_noteinvalidate(FluxHostState *R, XtkCtrl control, uint32_t mask);
bool             flux_host_stageinvalidate(Prepare *P, XtkCtrl control, uint32_t mask);
bool             flux_host_stagepropinvalidation(Prepare *P, XtkCtrl control, XtkPropertyId id);
bool             flux_host_stagelifecycle(Prepare *P, XtkCtrl control, bool create);
bool             flux_host_prepareinvalidations(Prepare *P);
void             flux_host_publishinvalidations(Prepare *P);
void             flux_host_purgesidecar(FluxHostState *R, XentNodeId node);

bool             flux_host_undopush(Prepare *P, Undo u);
bool             flux_host_deferdestroy(Prepare *P, XentNodeId node);
bool             flux_host_resolveref(Prepare const *P, XtkNodeRef ref, bool *ok, XtkCtrl *out);
void             flux_host_rollback(Prepare *P);
void             flux_host_preparefree(Prepare *P);

XtkBatchError    flux_host_preflight(XtkHost *host, XtkBatch *batch, XtkBatchDiag *diagnostic);
XtkBatchError    flux_host_prepare(XtkHost *host, XtkBatch *batch, XtkPrepare **out_prepare, XtkBatchDiag *diagnostic);
XtkBatchResult  *flux_host_commit(XtkHost *host, XtkPrepare *prepare, XtkBatchDiag *diagnostic);
void             flux_host_abort(XtkHost *host, XtkPrepare *prepare);

bool             flux_host_live(XtkHost const *host, XtkCtrl control);
uint64_t         flux_host_revision(XtkHost const *host);
XtkCtrl          flux_host_sceneroot(XtkHost const *host);
XtkCtrlId        flux_host_controltype(XtkHost const *host, XtkCtrl control);
XtkCtrl          flux_host_parent(XtkHost const *host, XtkCtrl control);
XtkCtrl          flux_host_firstchild(XtkHost const *host, XtkCtrl control);
XtkCtrl          flux_host_nextsibling(XtkHost const *host, XtkCtrl control);
XtkCtrlDesc const *flux_host_descriptor(XtkHost const *host, XtkCtrlId type);
bool               flux_host_property(
  XtkHost const *host, XtkCtrl control, XtkPropertyId property, XtkValueView *out_value, XtkChangeStamp *out_change
);
bool                       flux_host_resvalid(XtkHost const *host, XtkResource resource, XtkResourceTypeId type);
bool                       flux_host_resourceretain(XtkHost *host, XtkResource resource, XtkResourceTypeId type);
void                       flux_host_resourcerelease(XtkHost *host, XtkResource resource, XtkResourceTypeId type);
uint32_t                   flux_host_dispatch(XtkHost *host, XtkEvent const *event);

extern XtkHostVtable const flux_host_vtable;

#endif
