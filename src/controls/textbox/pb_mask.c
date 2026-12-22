#include "tb_internal.h"

static uint32_t pb_next_char(char const *src, uint32_t src_len, uint32_t pos) {
	uint32_t next = flux_utf8_next(src, src_len, pos);
	return (next <= pos || next > src_len) ? pos + 1 : next;
}

static uint32_t pb_count_chars_until(char const *src, uint32_t src_len, uint32_t byte_limit) {
	uint32_t cp  = 0;
	uint32_t pos = 0;
	uint32_t end = byte_limit < src_len ? byte_limit : src_len;
	while (pos < end && src [pos]) {
		pos = pb_next_char(src, src_len, pos);
		cp++;
	}
	return cp;
}

PbGlyph pb_glyph(uint32_t cp) {
	PbGlyph g = {{0}, 0u};
	if (cp == 0u || cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu)) cp = 0x25cfu;
	if (cp < 0x80u) {
		g.b [g.n++] = ( char ) cp;
		return g;
	}
	if (cp < 0x800u) { g.b [g.n++] = ( char ) (0xc0u | (cp >> 6)); }
	else if (cp < 0x10000u) {
		g.b [g.n++] = ( char ) (0xe0u | (cp >> 12));
		g.b [g.n++] = ( char ) (0x80u | ((cp >> 6) & 0x3fu));
	}
	else {
		g.b [g.n++] = ( char ) (0xf0u | (cp >> 18));
		g.b [g.n++] = ( char ) (0x80u | ((cp >> 12) & 0x3fu));
		g.b [g.n++] = ( char ) (0x80u | ((cp >> 6) & 0x3fu));
	}
	g.b [g.n++] = ( char ) (0x80u | (cp & 0x3fu));
	return g;
}

static bool pb_write_glyph(char *dst, uint32_t dst_cap, uint32_t *out, PbGlyph const *g) {
	if (*out + g->n >= dst_cap) return false;
	for (uint32_t i = 0u; i < g->n; i++) dst [(*out)++] = g->b [i];
	return true;
}

uint32_t pb_build_mask(char const *src, uint32_t src_len, char *dst, uint32_t dst_cap, PbGlyph g) {
	uint32_t out = 0;
	uint32_t pos = 0;
	while (pos < src_len && src [pos] && pb_write_glyph(dst, dst_cap, &out, &g)) pos = pb_next_char(src, src_len, pos);
	if (out < dst_cap) dst [out] = '\0';
	else if (dst_cap > 0) dst [dst_cap - 1] = '\0';
	return out;
}

uint32_t pb_mask_offset_to_original(char const *original, uint32_t original_len, uint32_t mask_byte_offset, PbGlyph g) {
	uint32_t target_cp = mask_byte_offset / g.n;
	uint32_t cp        = 0;
	uint32_t pos       = 0;
	while (pos < original_len && original [pos] && cp++ < target_cp) pos = pb_next_char(original, original_len, pos);
	return pos;
}

uint32_t
pb_original_offset_to_mask(char const *original, uint32_t original_len, uint32_t original_byte_offset, PbGlyph g) {
	return pb_count_chars_until(original, original_len, original_byte_offset) * g.n;
}
