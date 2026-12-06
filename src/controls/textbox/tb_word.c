#include "tb_internal.h"

#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include <cwinrt/Windows.Data.Text.h>
#include <cwinrt/factory.h>
#include <stdlib.h>
#include <string.h>

typedef enum TbWordClass
{
	TB_WC_WORD  = 0,
	TB_WC_SPACE = 1,
	TB_WC_PUNCT = 2,
} TbWordClass;

static bool tb_is_word_joiner(uint32_t cp) { return cp == 0x200cu || cp == 0x200du || cp == 0x0640u; }

static bool tb_is_combining_mark(wchar_t w) {
	WORD ct3 = 0;
	return GetStringTypeW(CT_CTYPE3, &w, 1, &ct3) && (ct3 & (C3_NONSPACING | C3_DIACRITIC | C3_VOWELMARK)) != 0;
}

static TbWordClass tb_classify_ascii(uint32_t cp) {
	if (cp >= 'a' && cp <= 'z') return TB_WC_WORD;
	if (cp >= 'A' && cp <= 'Z') return TB_WC_WORD;
	if ((cp >= '0' && cp <= '9') || cp == '_') return TB_WC_WORD;
	return TB_WC_PUNCT;
}

static TbWordClass tb_classify_wide(wchar_t w) {
	WORD ct1 = 0;
	if (!GetStringTypeW(CT_CTYPE1, &w, 1, &ct1)) return TB_WC_WORD;
	if (ct1 & (C1_SPACE | C1_BLANK)) return TB_WC_SPACE;
	if (tb_is_combining_mark(w)) return TB_WC_WORD;
	return (ct1 & C1_PUNCT) ? TB_WC_PUNCT : TB_WC_WORD;
}

static TbWordClass tb_classify_codepoint(uint32_t cp) {
	if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == 0x0bu || cp == 0x0cu) return TB_WC_SPACE;
	if (cp < 0x80u) return tb_classify_ascii(cp);
	if (tb_is_word_joiner(cp) || cp >= 0x10000u) return TB_WC_WORD;
	return tb_classify_wide(( wchar_t ) cp);
}

static uint32_t tb_decode_utf8_at(char const *s, uint32_t len, uint32_t pos, uint32_t *out_cp) {
	uint8_t      c0   = ( uint8_t ) s [pos];
	FluxUtf8Head head = flux_utf8_head(c0);
	if (head.len == 1u) return flux_utf8_accept(out_cp, head.cp, head.len);
	if (pos + head.len > len) return flux_utf8_fallback(c0, out_cp);
	for (uint32_t i = 1u; i < head.len; i++) {
		uint8_t cx = ( uint8_t ) s [pos + i];
		if (!flux_utf8_is_continuation(cx)) return flux_utf8_fallback(c0, out_cp);
		head.cp = (head.cp << 6) | (cx & 0x3fu);
	}
	return flux_utf8_scalar_valid(head) ? flux_utf8_accept(out_cp, head.cp, head.len) : flux_utf8_fallback(c0, out_cp);
}

static uint32_t tb_prev_utf8_pos(char const *s, uint32_t pos) {
	if (pos == 0u) return 0u;
	uint32_t p = pos - 1u;
	while (p > 0u && flux_utf8_is_continuation(( uint8_t ) s [p])) p--;
	return p;
}

static TbWordClass tb_class_at(char const *s, uint32_t len, uint32_t pos) {
	uint32_t cp = 0;
	( void ) tb_decode_utf8_at(s, len, pos, &cp);
	return tb_classify_codepoint(cp);
}

static uint32_t tb_fallback_word_start(char const *s, uint32_t len, uint32_t pos) {
	uint32_t p = pos > len ? len : pos;
	while (p > 0u) {
		uint32_t pp = tb_prev_utf8_pos(s, p);
		if (tb_class_at(s, len, pp) != TB_WC_SPACE) break;
		p = pp;
	}
	if (p == 0u) return 0u;
	TbWordClass target = tb_class_at(s, len, tb_prev_utf8_pos(s, p));
	while (p > 0u) {
		uint32_t pp = tb_prev_utf8_pos(s, p);
		if (tb_class_at(s, len, pp) != target) break;
		p = pp;
	}
	return p;
}

static uint32_t tb_fallback_word_end(char const *s, uint32_t len, uint32_t pos) {
	if (pos >= len) return len;
	TbWordClass target = tb_class_at(s, len, pos);
	uint32_t    p      = pos;
	while (p < len && tb_class_at(s, len, p) == target) p += tb_decode_utf8_at(s, len, p, NULL);
	if (target == TB_WC_SPACE) return p;
	while (p < len && tb_class_at(s, len, p) == TB_WC_SPACE) p += tb_decode_utf8_at(s, len, p, NULL);
	return p;
}

static WDATE_SelectableWordsSegmenter *tb_get_segmenter(char const *lang) {
	static char                            g_lang [32];
	static WDATE_SelectableWordsSegmenter *g_seg;
	char const                            *tag = (lang && lang [0]) ? lang : "und";
	if (g_seg && strncmp(g_lang, tag, sizeof(g_lang)) == 0) return g_seg;

	wchar_t wtag [32];
	if (MultiByteToWideChar(CP_UTF8, 0, tag, -1, wtag, 32) <= 0) return NULL;
	WDATE_ISelectableWordsSegmenterFactory *factory = NULL;
	HRESULT                                 hr      = cwinrt_factory_get_statics(
	  L"Windows.Data.Text.SelectableWordsSegmenter", &CWINRT_IID_WDATE_ISelectableWordsSegmenterFactory,
	  ( void ** ) &factory
	);
	if (FAILED(hr) || !factory) return NULL;

	cwinrt_hstring                  hlang = NULL;
	WDATE_SelectableWordsSegmenter *next  = NULL;
	if (SUCCEEDED(cwinrt_hstring_from(wtag, &hlang)))
		hr = wdate_selectable_words_segmenter_factory_create_with_language(factory, hlang, &next);
	if (FAILED(hr) || !next) ( void ) wdate_selectable_words_segmenter_new(&next);
	cwinrt_hstring_free(hlang);
	IUnknown_Release(( IUnknown * ) factory);
	if (!next) return NULL;

	if (g_seg) IUnknown_Release(( IUnknown * ) g_seg);
	g_seg = next;
	snprintf(g_lang, sizeof(g_lang), "%s", tag);
	return g_seg;
}

static bool tb_winrt_token_at(
  char const *s, uint32_t len, uint32_t byte_pos, char const *lang, uint32_t *out_start, uint32_t *out_end
) {
	WDATE_SelectableWordsSegmenter *seg = tb_get_segmenter(lang);
	if (!seg || byte_pos >= len) return false;
	int wlen = MultiByteToWideChar(CP_UTF8, 0, s, ( int ) len, NULL, 0);
	if (wlen <= 0) return false;

	wchar_t *ws = ( wchar_t * ) malloc((( size_t ) wlen + 1u) * sizeof(wchar_t));
	if (!ws) return false;
	MultiByteToWideChar(CP_UTF8, 0, s, ( int ) len, ws, wlen);
	ws [wlen]                          = 0;

	cwinrt_hstring               htext = NULL;
	WDATE_SelectableWordSegment *tok   = NULL;
	WDATE_TextSegment            ts    = {0};
	uint32_t                     u16   = flux_utf8_to_utf16_offset(s, len, byte_pos);
	bool                         ok    = SUCCEEDED(cwinrt_hstring_from(ws, &htext))
	                                  && SUCCEEDED(wdate_selectable_words_segmenter_get_token_at(seg, htext, u16, &tok))
	                                  && tok
	                                  && SUCCEEDED(wdate_selectable_word_segment_get__source_text_segment(tok, &ts))
	                                  && ts.Length > 0u;
	if (tok) IUnknown_Release(( IUnknown * ) tok);
	cwinrt_hstring_free(htext);
	free(ws);
	if (!ok) return false;
	*out_start = flux_utf16_to_utf8_offset(s, len, ts.StartPosition);
	*out_end   = flux_utf16_to_utf8_offset(s, len, ts.StartPosition + ts.Length);
	return *out_end > *out_start;
}

uint32_t tb_buffer_word_start(FluxTextBoxInputData *tb, uint32_t pos) {
	if (!tb || !tb->buffer || pos == 0u) return 0u;
	char const *s = tb_sync_content(tb);
	uint32_t    p = pos > tb->buf_len ? tb->buf_len : pos;
	while (p > 0u) {
		uint32_t pp = tb_prev_utf8_pos(s, p);
		if (tb_class_at(s, tb->buf_len, pp) != TB_WC_SPACE) break;
		p = pp;
	}
	if (p == 0u) return 0u;
	uint32_t    pp    = tb_prev_utf8_pos(s, p);
	char const *lang  = tb->ctx ? xent_resolved_lang(tb->ctx, tb->node) : NULL;
	uint32_t    start = 0u, end = 0u;
	if (tb_class_at(s, tb->buf_len, pp) == TB_WC_WORD && tb_winrt_token_at(s, tb->buf_len, pp, lang, &start, &end))
		return start;
	return tb_fallback_word_start(s, tb->buf_len, pos);
}

static uint32_t tb_skip_spaces(char const *s, uint32_t len, uint32_t p) {
	while (p < len && tb_class_at(s, len, p) == TB_WC_SPACE) p += tb_decode_utf8_at(s, len, p, NULL);
	return p;
}

uint32_t tb_buffer_word_end(FluxTextBoxInputData *tb, uint32_t pos) {
	if (!tb || !tb->buffer || pos >= tb->buf_len) return tb ? tb->buf_len : 0u;
	char const *s = tb_sync_content(tb);
	if (tb_class_at(s, tb->buf_len, pos) != TB_WC_WORD) return tb_fallback_word_end(s, tb->buf_len, pos);
	char const *lang  = tb->ctx ? xent_resolved_lang(tb->ctx, tb->node) : NULL;
	uint32_t    start = 0u, end = 0u;
	if (!tb_winrt_token_at(s, tb->buf_len, pos, lang, &start, &end)) return tb_fallback_word_end(s, tb->buf_len, pos);
	return tb_skip_spaces(s, tb->buf_len, end);
}
