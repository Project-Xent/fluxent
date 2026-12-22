#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "fluxent/flux_theme.h"
#include "theme/flux_theme_contrast.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
	#define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#endif

#include <cwinrt/event.h>
#include <cwinrt/Windows.UI.ViewManagement.h>

struct FluxTheme {
	FluxThemeMode     mode;
	FluxThemeColors   light;
	FluxThemeColors   dark;
	FluxThemeColors   current;
	uint32_t          version;
	WUIVI_UISettings *settings;
	cwinrt_token      accent_token;
	volatile LONG     accent_dirty;
	cwinrt_token      anim_token;
	volatile LONG     anim_dirty;
	bool              animations_enabled;
};

static volatile LONG g_anim_override   = -1;
static volatile LONG g_sys_anim_cached = -1;

static bool          theme_query_system_animations(void) {
#ifdef _WIN32
	BOOL enabled = TRUE;
	SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
	return enabled != FALSE;
#else
	return true;
#endif
}

static bool theme_query_animations_enabled(WUIVI_UISettings *settings) {
	bool enabled = true;
	if (settings) {
		BOOL val = TRUE;
		if (SUCCEEDED(wuivi_u_i_settings_get__animations_enabled(settings, &val))) {
			enabled = val != FALSE;
			InterlockedExchange(&g_sys_anim_cached, enabled ? 1 : 0);
			return enabled;
		}
	}
	enabled = theme_query_system_animations();
	InterlockedExchange(&g_sys_anim_cached, enabled ? 1 : 0);
	return enabled;
}

static void init_light_palette(FluxThemeColors *c) {
	c->ctrl_fill_default               = flux_color_rgba(255, 255, 255, 0xb3);
	c->ctrl_fill_secondary             = flux_color_rgba(249, 249, 249, 0x80);
	c->ctrl_fill_tertiary              = flux_color_rgba(249, 249, 249, 0x4d);
	c->ctrl_fill_disabled              = flux_color_rgba(249, 249, 249, 0x4d);
	c->ctrl_fill_input_active          = flux_color_rgba(255, 255, 255, 0xff);

	c->ctrl_alt_fill_secondary         = flux_color_rgba(0, 0, 0, 0x06);
	c->ctrl_alt_fill_tertiary          = flux_color_rgba(0, 0, 0, 0x0f);
	c->ctrl_alt_fill_quarternary       = flux_color_rgba(0, 0, 0, 0x18);
	c->ctrl_alt_fill_disabled          = flux_color_rgba(255, 255, 255, 0x00);

	c->subtle_fill_secondary           = flux_color_rgba(0, 0, 0, 0x09);
	c->subtle_fill_tertiary            = flux_color_rgba(0, 0, 0, 0x06);

	c->ctrl_stroke_default             = flux_color_rgba(0, 0, 0, 0x0f);
	c->ctrl_stroke_secondary           = flux_color_rgba(0, 0, 0, 0x29);
	c->ctrl_stroke_on_accent_default   = flux_color_rgba(255, 255, 255, 0x14);
	c->ctrl_stroke_on_accent_secondary = flux_color_rgba(0, 0, 0, 0x66);
	c->ctrl_strong_stroke_default      = flux_color_rgba(0, 0, 0, 0x72);
	c->ctrl_strong_stroke_disabled     = flux_color_rgba(0, 0, 0, 0x37);

	c->ctrl_solid_fill_default         = flux_color_rgba(255, 255, 255, 0xff);

	c->ctrl_strong_fill_default        = flux_color_rgba(0, 0, 0, 0x72);
	c->ctrl_strong_fill_disabled       = flux_color_rgba(0, 0, 0, 0x51);

	c->accent_default                  = flux_color_rgb(0, 95, 184);
	c->accent_secondary                = flux_color_rgba(0, 95, 184, 0xe6);
	c->accent_tertiary                 = flux_color_rgba(0, 95, 184, 0xcc);
	c->accent_disabled                 = flux_color_rgba(0, 0, 0, 0x37);

	c->text_primary                    = flux_color_rgba(0, 0, 0, 0xe4);
	c->text_secondary                  = flux_color_rgba(0, 0, 0, 0x9e);
	c->text_tertiary                   = flux_color_rgba(0, 0, 0, 0x72);
	c->text_disabled                   = flux_color_rgba(0, 0, 0, 0x5c);
	c->text_on_accent_primary          = flux_color_rgb(255, 255, 255);
	c->text_on_accent_secondary        = flux_color_rgba(255, 255, 255, 0xb3);
	c->text_on_accent_disabled         = flux_color_rgb(255, 255, 255);

	c->card_bg_default                 = flux_color_rgba(255, 255, 255, 0xb3);
	c->card_stroke_default             = flux_color_rgba(0, 0, 0, 0x0f);
	c->card_stroke_solid               = flux_color_rgb(235, 235, 235);
	c->divider_stroke_default          = flux_color_rgba(0, 0, 0, 0x0f);
	c->base_low                        = flux_color_rgba(0, 0, 0, 0x33);
	c->base_high                       = flux_color_rgb(0, 0, 0);
	c->base_medium                     = flux_color_rgba(0, 0, 0, 0x99);
	c->base_medium_low                 = flux_color_rgba(0, 0, 0, 0x66);
	c->system_accent                   = flux_color_rgb(0x00, 0x78, 0xd7);
	c->system_accent_light1            = flux_color_rgb(0x42, 0x9c, 0xe3);

	c->focus_stroke_outer              = flux_color_rgba(0, 0, 0, 0xe4);
	c->focus_stroke_inner              = flux_color_rgba(255, 255, 255, 0xb3);

	c->layer_default                   = flux_color_rgba(255, 255, 255, 0x80);
	c->layer_alt                       = flux_color_rgb(255, 255, 255);
	c->layer_on_mica_alt_default       = flux_color_rgba(255, 255, 255, 0xb3);
	c->layer_on_mica_alt_secondary     = flux_color_rgba(0, 0, 0, 0x0a);
	c->solid_background                = flux_color_rgb(243, 243, 243);
	c->solid_background_secondary      = flux_color_rgb(238, 238, 238);
	c->solid_background_tertiary       = flux_color_rgb(249, 249, 249);

	c->ctrl_on_image_default           = flux_color_rgba(255, 255, 255, 0xc9);
	c->ctrl_on_image_secondary         = flux_color_rgb(243, 243, 243);
	c->ctrl_on_image_tertiary          = flux_color_rgb(235, 235, 235);
	c->ctrl_on_image_disabled          = flux_color_rgba(255, 255, 255, 0x00);

	c->list_box_bg                     = flux_color_rgb(242, 242, 242);

	c->flip_nav_bg_default             = flux_color_rgba(252, 252, 252, 0xe6);
	c->flip_view_bg                    = flux_color_rgb(243, 243, 243);

	c->flyout_background               = flux_color_rgb(249, 249, 249);
	c->flyout_border                   = flux_color_rgba(0, 0, 0, 0x0f);

	c->accent_text_primary             = flux_color_rgb(0, 62, 146);
	c->accent_text_tertiary            = flux_color_rgb(0, 95, 184);
	c->accent_text_disabled            = flux_color_rgba(0, 0, 0, 0x5c);
}

static void init_dark_palette(FluxThemeColors *c) {
	c->ctrl_fill_default               = flux_color_rgba(255, 255, 255, 0x0f);
	c->ctrl_fill_secondary             = flux_color_rgba(255, 255, 255, 0x15);
	c->ctrl_fill_tertiary              = flux_color_rgba(255, 255, 255, 0x08);
	c->ctrl_fill_disabled              = flux_color_rgba(255, 255, 255, 0x0b);
	c->ctrl_fill_input_active          = flux_color_rgba(30, 30, 30, 0xb3);

	c->ctrl_alt_fill_secondary         = flux_color_rgba(0, 0, 0, 0x19);
	c->ctrl_alt_fill_tertiary          = flux_color_rgba(255, 255, 255, 0x0b);
	c->ctrl_alt_fill_quarternary       = flux_color_rgba(255, 255, 255, 0x12);
	c->ctrl_alt_fill_disabled          = flux_color_rgba(255, 255, 255, 0x00);

	c->subtle_fill_secondary           = flux_color_rgba(255, 255, 255, 0x0f);
	c->subtle_fill_tertiary            = flux_color_rgba(255, 255, 255, 0x0a);

	c->ctrl_stroke_default             = flux_color_rgba(255, 255, 255, 0x12);
	c->ctrl_stroke_secondary           = flux_color_rgba(255, 255, 255, 0x18);
	c->ctrl_stroke_on_accent_default   = flux_color_rgba(255, 255, 255, 0x14);
	c->ctrl_stroke_on_accent_secondary = flux_color_rgba(0, 0, 0, 0x23);
	c->ctrl_strong_stroke_default      = flux_color_rgba(255, 255, 255, 0x8b);
	c->ctrl_strong_stroke_disabled     = flux_color_rgba(255, 255, 255, 0x28);

	c->ctrl_solid_fill_default         = flux_color_rgb(69, 69, 69);

	c->ctrl_strong_fill_default        = flux_color_rgba(255, 255, 255, 0x8b);
	c->ctrl_strong_fill_disabled       = flux_color_rgba(255, 255, 255, 0x3f);

	c->accent_default                  = flux_color_rgb(96, 205, 255);
	c->accent_secondary                = flux_color_rgba(96, 205, 255, 0xe6);
	c->accent_tertiary                 = flux_color_rgba(96, 205, 255, 0xcc);
	c->accent_disabled                 = flux_color_rgba(255, 255, 255, 0x28);

	c->text_primary                    = flux_color_rgb(255, 255, 255);
	c->text_secondary                  = flux_color_rgba(255, 255, 255, 0xc5);
	c->text_tertiary                   = flux_color_rgba(255, 255, 255, 0x87);
	c->text_disabled                   = flux_color_rgba(255, 255, 255, 0x5d);
	c->text_on_accent_primary          = flux_color_rgb(0, 0, 0);
	c->text_on_accent_secondary        = flux_color_rgba(0, 0, 0, 0x80);
	c->text_on_accent_disabled         = flux_color_rgba(255, 255, 255, 0x87);

	c->card_bg_default                 = flux_color_rgba(255, 255, 255, 0x0d);
	c->card_stroke_default             = flux_color_rgba(0, 0, 0, 0x19);
	c->card_stroke_solid               = flux_color_rgb(28, 28, 28);
	c->divider_stroke_default          = flux_color_rgba(255, 255, 255, 0x15);
	c->base_low                        = flux_color_rgba(255, 255, 255, 0x33);
	c->base_high                       = flux_color_rgb(255, 255, 255);
	c->base_medium                     = flux_color_rgba(255, 255, 255, 0x99);
	c->base_medium_low                 = flux_color_rgba(255, 255, 255, 0x66);
	c->system_accent                   = flux_color_rgb(0x00, 0x78, 0xd7);
	c->system_accent_light1            = flux_color_rgb(0x42, 0x9c, 0xe3);

	c->focus_stroke_outer              = flux_color_rgb(255, 255, 255);
	c->focus_stroke_inner              = flux_color_rgba(0, 0, 0, 0xb3);

	c->layer_default                   = flux_color_rgba(58, 58, 58, 0x4c);
	c->layer_alt                       = flux_color_rgba(255, 255, 255, 0x0d);
	c->layer_on_mica_alt_default       = flux_color_rgba(58, 58, 58, 0x73);
	c->layer_on_mica_alt_secondary     = flux_color_rgba(255, 255, 255, 0x0f);
	c->solid_background                = flux_color_rgb(32, 32, 32);
	c->solid_background_secondary      = flux_color_rgb(28, 28, 28);
	c->solid_background_tertiary       = flux_color_rgb(40, 40, 40);

	c->ctrl_on_image_default           = flux_color_rgba(28, 28, 28, 0xb3);
	c->ctrl_on_image_secondary         = flux_color_rgb(26, 26, 26);
	c->ctrl_on_image_tertiary          = flux_color_rgb(19, 19, 19);
	c->ctrl_on_image_disabled          = flux_color_rgb(30, 30, 30);

	c->list_box_bg                     = flux_color_rgb(43, 43, 43);

	c->flip_nav_bg_default             = flux_color_rgba(44, 44, 44, 0xe6);
	c->flip_view_bg                    = flux_color_rgb(32, 32, 32);

	c->flyout_background               = flux_color_rgb(44, 44, 44);
	c->flyout_border                   = flux_color_rgba(0, 0, 0, 0x33);

	c->accent_text_primary             = flux_color_rgb(153, 235, 255);
	c->accent_text_tertiary            = flux_color_rgb(96, 205, 255);
	c->accent_text_disabled            = flux_color_rgba(255, 255, 255, 0x5d);
}

static void theme_apply_accent(FluxThemeColors *c, WUI_Color a) {
	c->accent_default   = flux_color_rgb(a.R, a.G, a.B);
	c->accent_secondary = flux_color_rgba(a.R, a.G, a.B, 0xe6);
	c->accent_tertiary  = flux_color_rgba(a.R, a.G, a.B, 0xcc);
}

static bool theme_read_accent(WUIVI_UISettings *settings, WUIVI_UIColorType type, WUI_Color *out) {
	if (!settings) return false;
	return SUCCEEDED(wuivi_u_i_settings_get_color_value(settings, type, out));
}

static void resolve_current(FluxTheme *tm) {
	if (flux_theme_systemcontrast()) {
		flux_theme_contrastpalette(&tm->current);
		return;
	}
	bool dark = false;
	switch (tm->mode) {
	case FLUX_THEME_LIGHT  : dark = false; break;
	case FLUX_THEME_DARK   : dark = true; break;
	case FLUX_THEME_SYSTEM : dark = flux_theme_systemdark(); break;
	}
	memcpy(&tm->current, dark ? &tm->dark : &tm->light, sizeof(FluxThemeColors));
}

static void theme_rebuild(FluxTheme *tm) {
	init_light_palette(&tm->light);
	init_dark_palette(&tm->dark);

	WUI_Color accent;
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_AccentDark1, &accent)) {
		theme_apply_accent(&tm->light, accent);
		tm->light.accent_text_tertiary = flux_color_rgb(accent.R, accent.G, accent.B);
	}
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_AccentLight2, &accent)) {
		theme_apply_accent(&tm->dark, accent);
		tm->dark.accent_text_tertiary = flux_color_rgb(accent.R, accent.G, accent.B);
	}
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_AccentDark2, &accent))
		tm->light.accent_text_primary = flux_color_rgb(accent.R, accent.G, accent.B);
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_AccentLight3, &accent))
		tm->dark.accent_text_primary = flux_color_rgb(accent.R, accent.G, accent.B);
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_Accent, &accent))
		tm->light.system_accent = tm->dark.system_accent = flux_color_rgb(accent.R, accent.G, accent.B);
	if (theme_read_accent(tm->settings, WUIVI_UIColorType_AccentLight1, &accent))
		tm->light.system_accent_light1 = tm->dark.system_accent_light1 = flux_color_rgb(accent.R, accent.G, accent.B);
	resolve_current(tm);
	tm->version++;
}

static void theme_on_color_values_changed(void *sender, void *args, void *ctx) {
	FluxTheme *tm = ( FluxTheme * ) ctx;
	( void ) sender;
	( void ) args;
	if (tm) InterlockedExchange(&tm->accent_dirty, 1);
}

static void theme_on_animations_enabled_changed(void *sender, void *args, void *ctx) {
	FluxTheme *tm = ( FluxTheme * ) ctx;
	( void ) sender;
	( void ) args;
	if (tm) InterlockedExchange(&tm->anim_dirty, 1);
	InterlockedExchange(&g_sys_anim_cached, -1);
}

FluxTheme *flux_theme_create(void) {
	FluxTheme *tm = calloc(1, sizeof(FluxTheme));
	if (!tm) return NULL;

	tm->mode    = FLUX_THEME_SYSTEM;
	tm->version = 1;

	if (SUCCEEDED(wuivi_u_i_settings_new(&tm->settings)) && tm->settings) {
		tm->accent_token = wuivi_u_i_settings_on_color_values_changed(tm->settings, theme_on_color_values_changed, tm);
		tm->anim_token
		  = wuivi_u_i_settings_on_animations_enabled_changed(tm->settings, theme_on_animations_enabled_changed, tm);
	}
	tm->animations_enabled = theme_query_animations_enabled(tm->settings);

	theme_rebuild(tm);
	return tm;
}

void flux_theme_destroy(FluxTheme *tm) {
	if (!tm) return;
	if (tm->settings) {
		if (tm->accent_token.value) wuivi_u_i_settings_off_color_values_changed(tm->settings, tm->accent_token);
		if (tm->anim_token.value) wuivi_u_i_settings_off_animations_enabled_changed(tm->settings, tm->anim_token);
		(( IUnknown * ) tm->settings)->lpVtbl->Release(( IUnknown * ) tm->settings);
	}
	free(tm);
}

void flux_theme_setmode(FluxTheme *tm, FluxThemeMode mode) {
	if (!tm) return;
	tm->mode               = mode;
	tm->animations_enabled = theme_query_animations_enabled(tm->settings);
	resolve_current(tm);
	tm->version++;
}

FluxThemeMode flux_theme_mode(FluxTheme const *tm) {
	if (!tm) return FLUX_THEME_LIGHT;
	return tm->mode;
}

FluxThemeColors const *flux_theme_colors(FluxTheme *tm) {
	if (!tm) return NULL;
	if (InterlockedExchange(&tm->accent_dirty, 0)) theme_rebuild(tm);
	return &tm->current;
}

FluxThemeColors const *flux_theme_defaults(void) {
	static FluxThemeColors c;
	static bool            ready = false;
	if (!ready) {
		init_light_palette(&c);
		ready = true;
	}
	return &c;
}

uint32_t flux_theme_ver(FluxTheme const *tm) {
	if (!tm) return 0;
	return tm->version;
}

bool flux_theme_systemdark(void) {
#ifdef _WIN32
	DWORD   value  = 1;
	DWORD   size   = sizeof(value);
	LSTATUS status = RegGetValueW(
	  HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
	  RRF_RT_REG_DWORD, NULL, &value, &size
	);
	if (status == ERROR_SUCCESS) return value == 0;
#endif
	return false;
}

bool flux_animations_enabled(void) {
	LONG ov = InterlockedCompareExchange(&g_anim_override, 0, 0);
	if (ov == 0) return false;
	if (ov == 1) return true;
	LONG cached = InterlockedCompareExchange(&g_sys_anim_cached, 0, 0);
	if (cached >= 0) return cached != 0;
	bool enabled = theme_query_system_animations();
	InterlockedExchange(&g_sys_anim_cached, enabled ? 1 : 0);
	return enabled;
}

bool flux_theme_animated(FluxTheme *tm) {
	LONG ov = InterlockedCompareExchange(&g_anim_override, 0, 0);
	if (ov == 0) return false;
	if (ov == 1) return true;
	if (!tm) return flux_animations_enabled();
	if (InterlockedExchange(&tm->anim_dirty, 0)) tm->animations_enabled = theme_query_animations_enabled(tm->settings);
	return tm->animations_enabled;
}

void flux_anim_override(int mode) {
	LONG v = mode < 0 ? -1 : (mode ? 1 : 0);
	InterlockedExchange(&g_anim_override, v);
}
