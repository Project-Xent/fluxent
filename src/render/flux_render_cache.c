#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include <cd2d.h>
#include "flux_render_cache.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define FLUX_RC_EVICT_AGE_FRAMES 120

typedef struct FluxCacheSlot {
	uint64_t        key;
	FluxCacheEntry *entry;
} FluxCacheSlot;

struct FluxRenderCache {
	FluxCacheSlot *slots;
	uint32_t       capacity;
	uint32_t       count;
	uint32_t       tombstones;
	uint32_t       max_entries;
	uint64_t       frame;
};

static FluxCacheEntry rc_tombstone;

static bool           rc_occupied(FluxCacheSlot const *s) { return s->entry && s->entry != &rc_tombstone; }

static uint32_t       rc_hash(uint64_t key, uint32_t cap) {
	uint64_t h  = key;
	h          ^= h >> 33;
	h          *= 0xff51afd7ed558ccdull;
	h          ^= h >> 33;
	h          *= 0xc4ceb9fe1a85ec53ull;
	h          ^= h >> 33;
	return ( uint32_t ) (h & ( uint64_t ) (cap - 1));
}

static void rc_entry_free(FluxCacheEntry *e) {
	if (e->bg_brush) ID2D1SolidColorBrush_Release(e->bg_brush);
	if (e->border_brush) ID2D1SolidColorBrush_Release(e->border_brush);
	free(e);
}

static bool rc_rehash(FluxRenderCache *cache, uint32_t new_cap) {
	FluxCacheSlot *slots = ( FluxCacheSlot * ) calloc(new_cap, sizeof(FluxCacheSlot));
	if (!slots) return false;

	for (uint32_t i = 0; i < cache->capacity; i++) {
		if (!rc_occupied(&cache->slots [i])) continue;
		uint32_t idx = rc_hash(cache->slots [i].key, new_cap);
		while (slots [idx].entry) idx = (idx + 1) & (new_cap - 1);
		slots [idx] = cache->slots [i];
	}

	free(cache->slots);
	cache->slots      = slots;
	cache->capacity   = new_cap;
	cache->tombstones = 0;
	return true;
}

static FluxCacheSlot *rc_find(FluxRenderCache const *cache, uint64_t key) {
	uint32_t idx = rc_hash(key, cache->capacity);
	while (cache->slots [idx].entry) {
		FluxCacheSlot *s = &cache->slots [idx];
		if (s->key == key && s->entry != &rc_tombstone) return s;
		idx = (idx + 1) & (cache->capacity - 1);
	}
	return NULL;
}

FluxRenderCache *flux_rcache_create(uint32_t max_entries) {
	FluxRenderCache *cache = ( FluxRenderCache * ) calloc(1, sizeof(*cache));
	if (!cache) return NULL;
	cache->max_entries = max_entries > 0 ? max_entries : 256;
	if (rc_rehash(cache, 64)) return cache;
	free(cache);
	return NULL;
}

void flux_rcache_destroy(FluxRenderCache *cache) {
	if (!cache) return;
	for (uint32_t i = 0; i < cache->capacity; i++)
		if (rc_occupied(&cache->slots [i])) rc_entry_free(cache->slots [i].entry);
	free(cache->slots);
	free(cache);
}

void flux_rcache_begin(FluxRenderCache *cache) {
	if (cache) cache->frame++;
}

FluxCacheEntry *flux_rcache_get(FluxRenderCache *cache, uint64_t node_id) {
	FluxCacheSlot *s = cache ? rc_find(cache, node_id) : NULL;
	if (!s) return NULL;
	s->entry->last_frame = cache->frame;
	return s->entry;
}

static bool rc_prepare_insert(FluxRenderCache *cache) {
	if (cache->count >= cache->max_entries) flux_rcache_evict(cache, FLUX_RC_EVICT_AGE_FRAMES);
	if ((cache->count + cache->tombstones) * 4 < cache->capacity * 3) return true;
	return rc_rehash(cache, cache->count * 2 < cache->capacity ? cache->capacity : cache->capacity * 2);
}

FluxCacheEntry *flux_rcache_ensure(FluxRenderCache *cache, uint64_t node_id) {
	FluxCacheEntry *existing = flux_rcache_get(cache, node_id);
	if (existing || !cache || !rc_prepare_insert(cache)) return existing;

	FluxCacheEntry *entry = ( FluxCacheEntry * ) calloc(1, sizeof(*entry));
	if (!entry) return NULL;
	uint32_t idx = rc_hash(node_id, cache->capacity);
	while (rc_occupied(&cache->slots [idx])) idx = (idx + 1) & (cache->capacity - 1);
	if (cache->slots [idx].entry) cache->tombstones--;
	cache->slots [idx] = (FluxCacheSlot) {.key = node_id, .entry = entry};
	cache->count++;
	entry->node_id    = node_id;
	entry->last_frame = cache->frame;
	return entry;
}

static void rc_delete_slot(FluxRenderCache *cache, FluxCacheSlot *s) {
	rc_entry_free(s->entry);
	s->entry = &rc_tombstone;
	cache->count--;
	cache->tombstones++;
}

void flux_rcache_remove(FluxRenderCache *cache, uint64_t node_id) {
	FluxCacheSlot *s = cache ? rc_find(cache, node_id) : NULL;
	if (s) rc_delete_slot(cache, s);
}

static FluxCacheSlot *rc_oldest_slot(FluxRenderCache const *cache) {
	FluxCacheSlot *oldest = NULL;
	uint64_t       frame  = cache->frame;
	for (uint32_t i = 0; i < cache->capacity; i++) {
		FluxCacheSlot *s = &cache->slots [i];
		if (!rc_occupied(s) || s->entry->last_frame >= frame) continue;
		frame  = s->entry->last_frame;
		oldest = s;
	}
	return oldest;
}

void flux_rcache_evict(FluxRenderCache *cache, uint64_t age_threshold) {
	if (!cache) return;
	for (uint32_t i = 0; i < cache->capacity; i++) {
		FluxCacheSlot *s = &cache->slots [i];
		if (rc_occupied(s) && cache->frame - s->entry->last_frame > age_threshold) rc_delete_slot(cache, s);
	}
	while (cache->count > cache->max_entries) {
		FluxCacheSlot *oldest = rc_oldest_slot(cache);
		if (!oldest) break;
		rc_delete_slot(cache, oldest);
	}
}

bool flux_rcache_entryanimating(FluxCacheEntry const *entry) {
	if (!entry) return false;
	return entry->hover_anim.active
	    || entry->press_anim.active
	    || entry->focus_anim.active
	    || entry->check_anim.active
	    || entry->slider_anim.active
	    || entry->progress_anim.active
	    || entry->scroll_anim_x.active
	    || entry->scroll_anim_y.active
	    || entry->color_anim.active;
}
