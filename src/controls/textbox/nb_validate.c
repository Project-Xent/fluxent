#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "tb_internal.h"
#include "bridge/flux_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <cwinrt/factory.h>
#include <cwinrt/hstring.h>
#include <cwinrt/Windows.Globalization.h>
#include <cwinrt/Windows.Globalization.NumberFormatting.h>
#include <cwinrt/Windows.System.UserProfile.h>
#include <windows.h>
#include <winstring.h>

bool nb_is_number_box(FluxTextBoxInputState *tb) { return tb->nb != NULL; }

bool nb_spin_enabled(FluxNBExt const *nb, bool up) {
	if (!nb || isnan(nb->value)) return false;
	if (nb->is_wrap_enabled || nb->validation != 0) return true;
	return up ? nb->value < nb->maximum : nb->value > nb->minimum;
}

static WGLNU_DecimalFormatter               *g_nb_formatter;
static WGLNU_SignificantDigitsNumberRounder *g_nb_rounder;
static bool                                  g_nb_formatter_ready;

static IID const                             kNbIterableStringIid = {
  0xe2fcc7c1, 0x3bfc, 0x5a0b, {0xb2, 0xb0, 0x72, 0xe7, 0x69, 0xd1, 0xcb, 0x7e}
};
static IID const kNbIteratorStringIid = {
  0x8c304ebb, 0x6615, 0x50a4, {0x88, 0x29, 0x87, 0x9e, 0xcd, 0x44, 0x32, 0x36}
};

typedef struct NbLanguage NbLanguage;

typedef struct NbLanguageVtbl {
	HRESULT(STDMETHODCALLTYPE *query)(NbLanguage *self, REFIID iid, void **out);
	ULONG(STDMETHODCALLTYPE *add_ref)(NbLanguage *self);
	ULONG(STDMETHODCALLTYPE *release)(NbLanguage *self);
	HRESULT(STDMETHODCALLTYPE *iids)(NbLanguage *self, ULONG *count, IID **iids);
	HRESULT(STDMETHODCALLTYPE *class_name)(NbLanguage *self, HSTRING *out);
	HRESULT(STDMETHODCALLTYPE *trust)(NbLanguage *self, int *out);
	HRESULT(STDMETHODCALLTYPE *at [4])(NbLanguage *self, void *out);
} NbLanguageVtbl;

struct NbLanguage {
	NbLanguageVtbl const *vtbl;
	LONG                  refs;
	HSTRING               tag;
	bool                  done;
};

static NbLanguage             *nb_language_new(NbLanguageVtbl const *vtbl, HSTRING tag);

static ULONG STDMETHODCALLTYPE nb_language_addref(NbLanguage *self) {
	return ( ULONG ) InterlockedIncrement(&self->refs);
}

static ULONG STDMETHODCALLTYPE nb_language_release(NbLanguage *self) {
	LONG left = InterlockedDecrement(&self->refs);
	if (left > 0) return ( ULONG ) left;
	WindowsDeleteString(self->tag);
	free(self);
	return 0u;
}

static HRESULT nb_language_query(NbLanguage *self, REFIID iid, IID const *own, void **out) {
	if (!out) return E_POINTER;
	*out = NULL;
	if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &IID_IInspectable) && !IsEqualIID(iid, own))
		return E_NOINTERFACE;
	nb_language_addref(self);
	*out = self;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_iterable_query(NbLanguage *self, REFIID iid, void **out) {
	return nb_language_query(self, iid, &kNbIterableStringIid, out);
}

static HRESULT STDMETHODCALLTYPE nb_iterator_query(NbLanguage *self, REFIID iid, void **out) {
	return nb_language_query(self, iid, &kNbIteratorStringIid, out);
}

static HRESULT STDMETHODCALLTYPE nb_language_iids(NbLanguage *self, ULONG *count, IID **iids) {
	( void ) self;
	*count = 0u;
	*iids  = NULL;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_language_class(NbLanguage *self, HSTRING *out) {
	( void ) self;
	*out = NULL;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_language_trust(NbLanguage *self, int *out) {
	( void ) self;
	*out = 0;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_iterator_current(NbLanguage *self, void *out) {
	if (!self->done) return WindowsDuplicateString(self->tag, ( HSTRING * ) out);
	*( HSTRING * ) out = NULL;
	return E_BOUNDS;
}

static HRESULT STDMETHODCALLTYPE nb_iterator_has(NbLanguage *self, void *out) {
	*( boolean * ) out = !self->done;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_iterator_next(NbLanguage *self, void *out) {
	self->done         = true;
	*( boolean * ) out = FALSE;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE nb_iterator_many(NbLanguage *self, UINT32 cap, HSTRING *items, UINT32 *count) {
	*count = 0u;
	if (self->done || cap == 0u) return S_OK;
	HRESULT hr = WindowsDuplicateString(self->tag, items);
	if (FAILED(hr)) return hr;
	self->done = true;
	*count     = 1u;
	return S_OK;
}

static NbLanguageVtbl const kNbIterator = {
  nb_iterator_query, nb_language_addref, nb_language_release, nb_language_iids, nb_language_class, nb_language_trust,
  {nb_iterator_current, nb_iterator_has, nb_iterator_next,
																									 (HRESULT(STDMETHODCALLTYPE *)(NbLanguage *, void *))( void * ) nb_iterator_many}
};

static HRESULT STDMETHODCALLTYPE nb_iterable_first(NbLanguage *self, void *out) {
	NbLanguage *it         = nb_language_new(&kNbIterator, self->tag);
	*( NbLanguage ** ) out = it;
	return it ? S_OK : E_OUTOFMEMORY;
}

static NbLanguageVtbl const kNbIterable = {
  nb_iterable_query, nb_language_addref, nb_language_release, nb_language_iids, nb_language_class, nb_language_trust,
  {nb_iterable_first}};

static NbLanguage *nb_language_new(NbLanguageVtbl const *vtbl, HSTRING tag) {
	NbLanguage *lang = ( NbLanguage * ) calloc(1, sizeof(NbLanguage));
	if (!lang) return NULL;
	lang->vtbl = vtbl;
	lang->refs = 1;
	if (SUCCEEDED(WindowsDuplicateString(tag, &lang->tag))) return lang;
	free(lang);
	return NULL;
}

static HSTRING nb_region_tag(void) {
	wchar_t name [LOCALE_NAME_MAX_LENGTH] = {0};
	if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) == 0) return NULL;
	wchar_t *sort = wcschr(name, L'_');
	if (sort) *sort = L'\0';
	cwinrt_hstring tag = NULL;
	BOOL           ok  = FALSE;
	if (FAILED(cwinrt_hstring_from(name, &tag))) return NULL;
	if (SUCCEEDED(wgl_language_is_well_formed(tag, &ok)) && ok) return tag;
	cwinrt_hstring_free(tag);
	return NULL;
}

static WGLNU_DecimalFormatter *nb_region_formatter(void) {
	WGLNU_IDecimalFormatterFactory *factory = NULL;
	WGLNU_DecimalFormatter         *out     = NULL;
	cwinrt_hstring                  region  = NULL;
	HSTRING                         tag     = nb_region_tag();
	NbLanguage                     *lang    = tag ? nb_language_new(&kNbIterable, tag) : NULL;
	if (lang
	    && SUCCEEDED(wsyus_globalization_preferences_get__home_geographic_region(&region))
	    && SUCCEEDED(cwinrt_factory_get_statics(
		  L"Windows.Globalization.NumberFormatting.DecimalFormatter", &CWINRT_IID_WGLNU_IDecimalFormatterFactory,
		  ( void ** ) &factory
		))
	    && FAILED(wglnu_decimal_formatter_factory_create_decimal_formatter(
		  factory, ( WFOCO_IIterable_HSTRING * ) lang, region, &out
		)))
		out = NULL;
	if (factory) (( IUnknown * ) factory)->lpVtbl->Release(( IUnknown * ) factory);
	if (region) cwinrt_hstring_free(region);
	if (lang) nb_language_release(lang);
	if (tag) cwinrt_hstring_free(tag);
	return out;
}

static WGLNU_DecimalFormatter *nb_formatter_options(WGLNU_DecimalFormatter *f) {
	void *options = NULL;
	if (!f) return NULL;
	if (FAILED((( IUnknown * ) f)
			->lpVtbl->QueryInterface(( IUnknown * ) f, &CWINRT_IID_WGLNU_INumberFormatterOptions, &options)))
		options = NULL;
	(( IUnknown * ) f)->lpVtbl->Release(( IUnknown * ) f);
	return ( WGLNU_DecimalFormatter * ) options;
}

static WGLNU_DecimalFormatter *nb_locale_formatter(void) {
	if (g_nb_formatter_ready) return g_nb_formatter;
	g_nb_formatter_ready = true;

	g_nb_formatter       = nb_formatter_options(nb_region_formatter());
	if (!g_nb_formatter && SUCCEEDED(wglnu_decimal_formatter_new(&g_nb_formatter)))
		g_nb_formatter = nb_formatter_options(g_nb_formatter);
	if (!g_nb_formatter) return NULL;
	wglnu_decimal_formatter_put__integer_digits(g_nb_formatter, 1);
	wglnu_decimal_formatter_put__fraction_digits(g_nb_formatter, 0);
	if (FAILED(wglnu_significant_digits_number_rounder_new(&g_nb_rounder))) g_nb_rounder = NULL;
	if (g_nb_rounder) wglnu_significant_digits_number_rounder_put__significant_digits(g_nb_rounder, 10u);
	return g_nb_formatter;
}

static char *nb_hstring_text(cwinrt_hstring hs) {
	UINT32         len  = 0;
	wchar_t const *wide = WindowsGetStringRawBuffer(hs, &len);
	int            need = len ? WideCharToMultiByte(CP_UTF8, 0, wide, ( int ) len, NULL, 0, NULL, NULL) : 0;
	char          *out  = need > 0 ? ( char * ) malloc(( size_t ) need + 1u) : NULL;
	if (!out) return NULL;
	WideCharToMultiByte(CP_UTF8, 0, wide, ( int ) len, out, need, NULL, NULL);
	out [need] = '\0';
	return out;
}

static char *nb_format_value(double v) {
	WGLNU_DecimalFormatter *f       = nb_locale_formatter();
	double                  rounded = v;
	cwinrt_hstring          hs      = NULL;
	if (g_nb_rounder && FAILED(wglnu_significant_digits_number_rounder_round_double(g_nb_rounder, v, &rounded)))
		rounded = v;
	if (f && SUCCEEDED(wglnu_decimal_formatter_format_double(f, rounded, &hs))) {
		char *text = nb_hstring_text(hs);
		cwinrt_hstring_free(hs);
		if (text) return text;
	}
	char plain [64];
	snprintf(plain, sizeof(plain), "%.10g", v);
	return _strdup(plain);
}

void nb_coerce_value(FluxTextBoxInputState *tb) {
	double v = tb->nb->value;
	if (isnan(v) || tb->nb->validation != 0) return;
	if (v > tb->nb->maximum) tb->nb->value = tb->nb->maximum;
	else if (v < tb->nb->minimum) tb->nb->value = tb->nb->minimum;
}

void nb_sync_semantics(FluxTextBoxInputState *tb) {
	xent_sem_setvalue(tb->ctx, tb->node, ( float ) tb->nb->value, ( float ) tb->nb->minimum, ( float ) tb->nb->maximum);
	xent_sem_setexpanded(tb->ctx, tb->node, tb->nb->spin_placement == 2);
}

void nb_update_text_to_value(FluxTextBoxInputState *tb) {
	char *text = isnan(tb->nb->value) ? _strdup("") : nb_format_value(tb->nb->value);
	if (!text) return;

	bool ok = tb_replace_text(tb, text);
	free(text);
	if (!ok) return;

	tb->nb->text_updating = true;
	tb_update_scroll(tb);
	tb->nb->text_updating = false;
}

static bool nb_apply_value(FluxTextBoxInputState *tb, double new_value, double *applied) {
	if (tb->nb->value_updating) return false;
	double old             = tb->nb->value;
	tb->nb->value_updating = true;

	tb->nb->value          = new_value;
	nb_coerce_value(tb);
	nb_update_text_to_value(tb);
	nb_sync_semantics(tb);
	if (tb->nb->popup) nb_popup_sync(tb);
	tb->nb->value_updating = false;

	new_value              = tb->nb->value;
	if (applied) *applied = new_value;
	return (new_value != old) && !(isnan(new_value) && isnan(old));
}

static void nb_notify_value(FluxTextBoxInputState *tb, double value) {
	void  (*notify)(void *, double) = tb->nb->on_value_change;
	void *notify_ctx                = tb->nb->on_value_change_ctx;
	flux_input_routeevent(
	  flux_store_host(tb->store), tb->node, XTK_EVENT_CHANGE_F64,
	  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_F64, .u.f64 = value}, XTK_EVENT_CAUSE_USER
	);
	if (notify) notify(notify_ctx, value);
}

void nb_project_value(FluxTextBoxInputState *tb, double new_value) { ( void ) nb_apply_value(tb, new_value, NULL); }

static bool nb_unwrap_double(void *ref, double *out) {
	if (!ref) return false;
	typedef HRESULT(__stdcall * value_fn)(void *self, double *out);
	value_fn fn = ( value_fn ) (( void ** ) (( IUnknown * ) ref)->lpVtbl) [6];
	HRESULT  hr = fn(ref, out);
	(( IUnknown * ) ref)->lpVtbl->Release(( IUnknown * ) ref);
	return SUCCEEDED(hr);
}

static bool nb_parse_strtod(char const *s, double *out) {
	char  *end = NULL;
	double v   = strtod(s, &end);
	if (end == s) return false;
	while (*end == ' ' || *end == '\t') end++;
	if (*end != '\0') return false;
	*out = v;
	return true;
}

static bool nb_parse(char const *s, double *out) {
	WGLNU_DecimalFormatter *f = nb_locale_formatter();
	cwinrt_hstring          hs;
	if (!f) return nb_parse_strtod(s, out);
	if (FAILED(cwinrt_hstring_from_utf8(s, &hs))) return false;
	double *ref = NULL;
	HRESULT hr  = wglnu_decimal_formatter_parse_double(f, hs, &ref);
	cwinrt_hstring_free(hs);
	return SUCCEEDED(hr) && ref && nb_unwrap_double(ref, out);
}

static char *nb_trimmed(FluxTextBoxInputState *tb) {
	char const *s = tb_sync_content(tb);
	size_t      n = tb->buf_len;
	while (n > 0 && strchr(" \t\r\n\f\v", *s)) s++, n--;
	while (n > 0 && strchr(" \t\r\n\f\v", s [n - 1])) n--;
	char *out = ( char * ) malloc(n + 1u);
	if (!out) return NULL;
	memcpy(out, s, n);
	out [n] = '\0';
	return out;
}

static bool nb_parse_text(FluxTextBoxInputState *tb, char const *text, double *out) {
	return tb->nb->accepts_expression ? nb_expr_compute(text, nb_parse, out) : nb_parse(text, out);
}

static bool nb_apply_input(FluxTextBoxInputState *tb, double *applied) {
	char *text = tb->buffer ? nb_trimmed(tb) : NULL;
	if (!text || !text [0]) {
		free(text);
		return nb_apply_value(tb, NAN, applied);
	}

	double parsed;
	bool   ok = nb_parse_text(tb, text, &parsed);
	free(text);
	if (!ok) {
		if (tb->nb->validation == 0) nb_update_text_to_value(tb);
		return false;
	}
	if (parsed != tb->nb->value) return nb_apply_value(tb, parsed, applied);
	nb_update_text_to_value(tb);
	return false;
}

void nb_validate_input(FluxTextBoxInputState *tb) {
	double applied;
	if (nb_apply_input(tb, &applied)) nb_notify_value(tb, applied);
}

static double nb_wrap(double v, double min, double max) {
	if (v > max) return min;
	if (v < min) return max;
	return v;
}

void nb_step_value(FluxTextBoxInputState *tb, double change) {
	if (tb->app) flux_app_redraw(tb->app);
	double applied;
	bool   changed = nb_apply_input(tb, &applied);

	double v       = tb->nb->value;
	if (isnan(v)) {
		if (changed) nb_notify_value(tb, applied);
		return;
	}

	v += change;
	if (tb->nb->is_wrap_enabled) v = nb_wrap(v, tb->nb->minimum, tb->nb->maximum);

	if (nb_apply_value(tb, v, &applied)) changed = true;
	tb->base.cursor_position = tb->buf_len;
	tb->base.selection_start = tb->buf_len;
	tb->base.selection_end   = tb->buf_len;
	tb_update_scroll(tb);
	if (changed) nb_notify_value(tb, applied);
}
