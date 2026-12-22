#include "render/flux_resource_intern.h"
#include "render/flux_image.h"
#include <fluxent/flux_host.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

typedef struct FluxResourceSlot {
	uint32_t gen;
	bool     occupied;
	bool     is_memory;
	char    *path;
} FluxResourceSlot;

static SRWLOCK           g_res_lock = SRWLOCK_INIT;
static FluxResourceSlot *g_slots;
static uint32_t          g_count;
static uint32_t          g_cap;

static char             *res_dup(char const *s) {
	if (!s) return NULL;
	size_t n = strlen(s) + 1u;
	char  *p = ( char * ) malloc(n);
	if (p) memcpy(p, s, n);
	return p;
}

static XentResourceId make_res_id(uint32_t idx, uint32_t gen) {
	return (( XentResourceId ) gen << 32u) | ( XentResourceId ) (idx + 1u);
}

static bool res_reserve(uint32_t need) {
	if (need <= g_cap) return true;
	uint32_t cap = g_cap ? g_cap * 2u : 256u;
	if (cap < need) cap = need;
	FluxResourceSlot *next = ( FluxResourceSlot * ) realloc(g_slots, sizeof(*next) * ( size_t ) cap);
	if (!next) return false;
	memset(next + g_cap, 0, sizeof(*next) * ( size_t ) (cap - g_cap));
	g_slots = next;
	g_cap   = cap;
	return true;
}

static int res_alloc_slot(void) {
	for (uint32_t i = 0; i < g_count; i++)
		if (!g_slots [i].occupied) return ( int ) i;
	if (!res_reserve(g_count + 1u)) return -1;
	return ( int ) g_count++;
}

static uint32_t next_gen(uint32_t prev) {
	uint32_t g = prev + 1u;
	return g ? g : 1u;
}

static XentResourceId lookup_slot(XentResourceId id, uint32_t *out_idx) {
	if (id == XENT_RESOURCE_INVALID) return XENT_RESOURCE_INVALID;
	uint32_t idx = ( uint32_t ) (id & 0xffffffffu);
	uint32_t gen = ( uint32_t ) (id >> 32u);
	if (idx == 0u || gen == 0u) return XENT_RESOURCE_INVALID;
	idx--;
	if (idx >= g_count || !g_slots [idx].occupied || g_slots [idx].gen != gen) return XENT_RESOURCE_INVALID;
	*out_idx = idx;
	return id;
}

XentResourceId flux_resource_internpath(char const *path) {
	if (!path || !path [0]) return XENT_RESOURCE_INVALID;
	AcquireSRWLockExclusive(&g_res_lock);
	for (uint32_t i = 0; i < g_count; i++) {
		if (g_slots [i].occupied && g_slots [i].path && strcmp(g_slots [i].path, path) == 0) {
			XentResourceId id = make_res_id(i, g_slots [i].gen);
			ReleaseSRWLockExclusive(&g_res_lock);
			return id;
		}
	}
	int   idx = strncmp(path, "mem://", 6) != 0 ? res_alloc_slot() : -1;
	char *dup = idx >= 0 ? res_dup(path) : NULL;
	if (!dup) {
		ReleaseSRWLockExclusive(&g_res_lock);
		return XENT_RESOURCE_INVALID;
	}
	uint32_t gen      = next_gen(g_slots [idx].gen);
	g_slots [idx]     = (FluxResourceSlot) {.gen = gen, .occupied = true, .is_memory = false, .path = dup};
	XentResourceId id = make_res_id(( uint32_t ) idx, gen);
	ReleaseSRWLockExclusive(&g_res_lock);
	return id;
}

char const *flux_resource_path(XentResourceId id) {
	AcquireSRWLockShared(&g_res_lock);
	uint32_t    idx  = 0u;
	char const *path = lookup_slot(id, &idx) != XENT_RESOURCE_INVALID ? g_slots [idx].path : NULL;
	ReleaseSRWLockShared(&g_res_lock);
	return path;
}

XtkResource flux_image_respath(char const *path) { return ( XtkResource ) flux_resource_internpath(path); }

XtkResource
flux_image_respixels(void const *pixels, uint32_t width, uint32_t height, uint32_t stride, FluxPixelFormat format) {
	AcquireSRWLockExclusive(&g_res_lock);
	int idx = res_alloc_slot();
	if (idx < 0) {
		ReleaseSRWLockExclusive(&g_res_lock);
		return XENT_RESOURCE_INVALID;
	}
	uint32_t gen = next_gen(g_slots [idx].gen);
	char     uri [48];
	snprintf(uri, sizeof(uri), "mem://%u_%u", ( unsigned ) idx, ( unsigned ) gen);
	char *dup = res_dup(uri);
	if (!dup) {
		ReleaseSRWLockExclusive(&g_res_lock);
		return XENT_RESOURCE_INVALID;
	}
	g_slots [idx] = (FluxResourceSlot) {.gen = gen, .occupied = true, .is_memory = true, .path = dup};
	ReleaseSRWLockExclusive(&g_res_lock);

	if (flux_image_createmem(dup, pixels, width, height, stride, format))
		return ( XtkResource ) make_res_id(( uint32_t ) idx, gen);

	AcquireSRWLockExclusive(&g_res_lock);
	if (g_slots [idx].occupied && g_slots [idx].gen == gen) {
		free(g_slots [idx].path);
		g_slots [idx].path     = NULL;
		g_slots [idx].occupied = false;
	}
	ReleaseSRWLockExclusive(&g_res_lock);
	return XENT_RESOURCE_INVALID;
}

bool flux_image_resupdate(
  XtkResource res, void const *pixels, uint32_t width, uint32_t height, uint32_t stride, FluxPixelFormat format
) {
	char uri [48] = {0};
	AcquireSRWLockShared(&g_res_lock);
	uint32_t idx = 0u;
	bool     ok  = lookup_slot(( XentResourceId ) res, &idx) != XENT_RESOURCE_INVALID && g_slots [idx].is_memory;
	if (ok && g_slots [idx].path) snprintf(uri, sizeof(uri), "%s", g_slots [idx].path);
	ReleaseSRWLockShared(&g_res_lock);
	return ok && uri [0] && flux_image_updatemem(uri, pixels, width, height, stride, format);
}

void flux_image_resfree(XtkResource res) {
	char *uri = NULL;
	AcquireSRWLockExclusive(&g_res_lock);
	uint32_t idx = 0u;
	if (lookup_slot(( XentResourceId ) res, &idx) != XENT_RESOURCE_INVALID && g_slots [idx].is_memory) {
		uri                     = g_slots [idx].path;
		g_slots [idx].path      = NULL;
		g_slots [idx].occupied  = false;
		g_slots [idx].is_memory = false;
	}
	ReleaseSRWLockExclusive(&g_res_lock);
	if (!uri) return;
	flux_image_freemem(uri);
	free(uri);
}
