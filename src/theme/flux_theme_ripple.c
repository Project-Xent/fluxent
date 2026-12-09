#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "theme/flux_theme_ripple.h"
#include "render/flux_anim.h"

#include <cd2d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FLUX_RIPPLE_DIAMETER_SPEED_PX_PER_SEC 3500.0
#define FLUX_RIPPLE_MIN_DURATION_SECS         0.38
#define FLUX_RIPPLE_MAX_DURATION_SECS         0.78
#define FLUX_RIPPLE_HALF_PI                   1.5707963267948966f

static float ripple_clampf(float v, float lo, float hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static double ripple_clampd(double v, double lo, double hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static float ripple_max_corner_distance(float ox, float oy, float w, float h) {
	float dx0 = ox;
	float dx1 = w - ox;
	float dy0 = oy;
	float dy1 = h - oy;
	float d0  = hypotf(dx0, dy0);
	float d1  = hypotf(dx1, dy0);
	float d2  = hypotf(dx0, dy1);
	float d3  = hypotf(dx1, dy1);
	return fmaxf(fmaxf(d0, d1), fmaxf(d2, d3));
}

static float ripple_sine_ease_out(float t) { return sinf(ripple_clampf(t, 0.0f, 1.0f) * FLUX_RIPPLE_HALF_PI); }

static void  ripple_release_gpu(FluxThemeRipple *r) {
	if (r->brush) {
		ID2D1BitmapBrush_Release(r->brush);
		r->brush = NULL;
	}
	if (r->bitmap) {
		ID2D1Bitmap_Release(r->bitmap);
		r->bitmap = NULL;
	}
	r->device_key = NULL;
}

void flux_themeripple_reset(FluxThemeRipple *r) {
	if (!r) return;
	ripple_release_gpu(r);
	free(r->bgra);
	memset(r, 0, sizeof(*r));
}

bool        flux_themeripple_active(FluxThemeRipple const *r) { return r && r->active; }

static bool ripple_capture_client_bgra(HWND hwnd, uint8_t **out_bgra, uint32_t *out_w, uint32_t *out_h) {
	if (!hwnd || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;

	RECT rc;
	if (!GetClientRect(hwnd, &rc)) return false;
	int width  = rc.right - rc.left;
	int height = rc.bottom - rc.top;
	if (width <= 0 || height <= 0) return false;

	POINT origin = {0, 0};
	if (!ClientToScreen(hwnd, &origin)) return false;

	HDC screen_dc = GetDC(NULL);
	if (!screen_dc) return false;

	HDC mem_dc = CreateCompatibleDC(screen_dc);
	if (!mem_dc) {
		ReleaseDC(NULL, screen_dc);
		return false;
	}

	BITMAPINFO bmi;
	memset(&bmi, 0, sizeof(bmi));
	bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth       = width;
	bmi.bmiHeader.biHeight      = -height;
	bmi.bmiHeader.biPlanes      = 1;
	bmi.bmiHeader.biBitCount    = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	void   *bits                = NULL;
	HBITMAP dib                 = CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!dib || !bits) {
		if (dib) DeleteObject(dib);
		DeleteDC(mem_dc);
		ReleaseDC(NULL, screen_dc);
		return false;
	}

	HGDIOBJ old_obj = SelectObject(mem_dc, dib);
	BOOL    ok      = BitBlt(mem_dc, 0, 0, width, height, screen_dc, origin.x, origin.y, SRCCOPY);

	bool    copied  = false;
	if (ok) {
		size_t   byte_len = ( size_t ) width * ( size_t ) height * 4u;
		uint8_t *buf      = ( uint8_t * ) malloc(byte_len);
		if (buf) {
			memcpy(buf, bits, byte_len);
			for (size_t i = 3u; i < byte_len; i += 4u) buf [i] = 0xffu;
			*out_bgra = buf;
			*out_w    = ( uint32_t ) width;
			*out_h    = ( uint32_t ) height;
			copied    = true;
		}
	}

	SelectObject(mem_dc, old_obj);
	DeleteObject(dib);
	DeleteDC(mem_dc);
	ReleaseDC(NULL, screen_dc);
	return copied;
}

void flux_themeripple_start(
  FluxThemeRipple *r, HWND hwnd, FluxSize logical_size, float origin_x, float origin_y, bool to_dark, FluxColor accent,
  double now_s
) {
	if (!r) return;
	flux_themeripple_reset(r);

	float w     = fmaxf(logical_size.w, 1.0f);
	float h     = fmaxf(logical_size.h, 1.0f);
	float ox    = ripple_clampf(origin_x, 0.0f, w);
	float oy    = ripple_clampf(origin_y, 0.0f, h);
	float max_r = ripple_max_corner_distance(ox, oy, w, h);

	( void ) ripple_capture_client_bgra(hwnd, &r->bgra, &r->phys_w, &r->phys_h);
	r->active     = true;
	r->origin_x   = ox;
	r->origin_y   = oy;
	r->start_time = now_s;
	r->duration   = ripple_clampd(
	  (( double ) max_r * 2.0) / FLUX_RIPPLE_DIAMETER_SPEED_PX_PER_SEC, FLUX_RIPPLE_MIN_DURATION_SECS,
	  FLUX_RIPPLE_MAX_DURATION_SECS
	);
	r->to_dark = to_dark;
	r->accent  = accent;
}

static ID2D1PathGeometry *
ripple_build_cutout_path(ID2D1Factory *factory, float w, float h, float ox, float oy, float radius) {
	ID2D1PathGeometry *path = NULL;
	if (FAILED(ID2D1Factory_CreatePathGeometry(factory, &path)) || !path) return NULL;

	ID2D1GeometrySink *sink = NULL;
	if (FAILED(ID2D1PathGeometry_Open(path, &sink)) || !sink) {
		ID2D1PathGeometry_Release(path);
		return NULL;
	}

	ID2D1GeometrySink_SetFillMode(sink, D2D1_FILL_MODE_ALTERNATE);

	float const pad = 2.0f;
	ID2D1GeometrySink_BeginFigure(sink, (D2D_POINT_2F) {-pad, -pad}, D2D1_FIGURE_BEGIN_FILLED);
	ID2D1GeometrySink_AddLine(sink, (D2D_POINT_2F) {w + pad, -pad});
	ID2D1GeometrySink_AddLine(sink, (D2D_POINT_2F) {w + pad, h + pad});
	ID2D1GeometrySink_AddLine(sink, (D2D_POINT_2F) {-pad, h + pad});
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);

	if (radius >= 0.5f) {
		D2D1_ARC_SEGMENT top_arc = {
		  .point          = {ox + radius, oy    },
		  .size           = {radius,      radius},
		  .rotationAngle  = 0.0f,
		  .sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE,
		  .arcSize        = D2D1_ARC_SIZE_SMALL,
		};
		D2D1_ARC_SEGMENT bot_arc = {
		  .point          = {ox - radius, oy    },
		  .size           = {radius,      radius},
		  .rotationAngle  = 0.0f,
		  .sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE,
		  .arcSize        = D2D1_ARC_SIZE_SMALL,
		};
		ID2D1GeometrySink_BeginFigure(sink, (D2D_POINT_2F) {ox - radius, oy}, D2D1_FIGURE_BEGIN_FILLED);
		ID2D1GeometrySink_AddArc(sink, &top_arc);
		ID2D1GeometrySink_AddArc(sink, &bot_arc);
		ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
	}

	HRESULT hr = ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);
	if (FAILED(hr)) {
		ID2D1PathGeometry_Release(path);
		return NULL;
	}
	return path;
}

static bool ripple_ensure_brush(FluxThemeRipple *r, ID2D1DeviceContext *dc, float logical_w, float logical_h) {
	ID2D1Device *dev = NULL;
	ID2D1DeviceContext_GetDevice(dc, &dev);
	void *key = dev ? ( void * ) dev : ( void * ) dc;
	if (dev) ID2D1Device_Release(dev);

	if (r->device_key != key) {
		ripple_release_gpu(r);
		r->device_key = key;
	}

	if (!r->bitmap) {
		D2D1_BITMAP_PROPERTIES props = {
		  .pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
		  .dpiX        = 96.0f,
		  .dpiY        = 96.0f,
		};
		D2D_SIZE_U sz = {r->phys_w, r->phys_h};
		if (FAILED(ID2D1DeviceContext_CreateBitmap(dc, sz, r->bgra, r->phys_w * 4u, &props, &r->bitmap)) || !r->bitmap)
			return false;
	}

	if (!r->brush) {
		D2D1_BITMAP_BRUSH_PROPERTIES bbp = {
		  .extendModeX       = D2D1_EXTEND_MODE_CLAMP,
		  .extendModeY       = D2D1_EXTEND_MODE_CLAMP,
		  .interpolationMode = D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
		};
		if (FAILED(ID2D1DeviceContext_CreateBitmapBrush(dc, r->bitmap, &bbp, NULL, &r->brush)) || !r->brush)
			return false;
	}

	D2D_MATRIX_3X2_F xform = {
	  ._11 = logical_w / ( float ) r->phys_w,
	  ._12 = 0.0f,
	  ._21 = 0.0f,
	  ._22 = logical_h / ( float ) r->phys_h,
	  ._31 = 0.0f,
	  ._32 = 0.0f,
	};
	ID2D1BitmapBrush_SetTransform(r->brush, &xform);
	return true;
}

static void ripple_paint_fallback(
  FluxThemeRipple const *r, ID2D1DeviceContext *dc, ID2D1Factory *factory, ID2D1SolidColorBrush *solid_brush,
  float logical_w, float logical_h, float ox, float oy, float max_r, float raw_t
) {
	if (!solid_brush) return;

	float fallback_r  = fmaxf(max_r * flux_cubic_bezier(raw_t, 0.22f, 1.0f, 0.36f, 1.0f), 1.0f);
	float fade        = ripple_clampf(1.0f - raw_t, 0.0f, 1.0f);
	float outer_alpha = 0.62f * powf(fade, 1.35f);

	if (outer_alpha > 0.004f) {
		ID2D1PathGeometry *path = ripple_build_cutout_path(factory, logical_w, logical_h, ox, oy, fallback_r);
		if (path) {
			FluxColor    base = r->to_dark ? flux_color_rgb(245, 246, 250) : flux_color_rgb(16, 18, 24);
			D2D1_COLOR_F col  = {flux_color_rf(base), flux_color_gf(base), flux_color_bf(base), outer_alpha};
			ID2D1SolidColorBrush_SetColor(solid_brush, &col);
			ID2D1DeviceContext_FillGeometry(dc, ( ID2D1Geometry * ) path, ( ID2D1Brush * ) solid_brush, NULL);
			ID2D1PathGeometry_Release(path);
		}
	}

	FluxColor    tint = r->to_dark ? flux_color_rgb(140, 196, 255) : flux_color_rgb(255, 255, 255);
	FluxColor    ring = flux_anim_lerpcolor(r->accent, tint, 0.25f);
	D2D1_COLOR_F rcol = {flux_color_rf(ring), flux_color_gf(ring), flux_color_bf(ring), 0.5f * fade};
	ID2D1SolidColorBrush_SetColor(solid_brush, &rcol);
	D2D1_ELLIPSE e = {
	  .point = {ox, oy},
        .radiusX = fallback_r, .radiusY = fallback_r
    };
	ID2D1RenderTarget_DrawEllipse(( ID2D1RenderTarget * ) dc, &e, ( ID2D1Brush * ) solid_brush, 2.0f, NULL);
}

bool flux_themeripple_paint(
  FluxThemeRipple *r, ID2D1DeviceContext *dc, ID2D1SolidColorBrush *solid_brush, float logical_w, float logical_h,
  double now_s, bool animations_enabled
) {
	if (!r || !r->active) return false;
	if (!dc || logical_w <= 0.0f || logical_h <= 0.0f) return true;

	float raw_t = ( float ) ((now_s - r->start_time) / fmax(r->duration, 0.001));
	if (!animations_enabled || raw_t >= 1.0f) {
		flux_themeripple_reset(r);
		return false;
	}

	ID2D1Factory *factory = NULL;
	ID2D1DeviceContext_GetFactory(dc, &factory);
	if (!factory) return true;

	float ox       = ripple_clampf(r->origin_x, 0.0f, logical_w);
	float oy       = ripple_clampf(r->origin_y, 0.0f, logical_h);
	float max_r    = ripple_max_corner_distance(ox, oy, logical_w, logical_h) + 4.0f;
	float progress = ripple_sine_ease_out(raw_t);
	float radius   = fmaxf(max_r * progress, 0.0f);

	if (r->bgra && r->phys_w > 0u && r->phys_h > 0u && ripple_ensure_brush(r, dc, logical_w, logical_h)) {
		ID2D1PathGeometry *path = ripple_build_cutout_path(factory, logical_w, logical_h, ox, oy, radius);
		if (path) {
			ID2D1DeviceContext_FillGeometry(dc, ( ID2D1Geometry * ) path, ( ID2D1Brush * ) r->brush, NULL);
			ID2D1PathGeometry_Release(path);
		}
	}
	else { ripple_paint_fallback(r, dc, factory, solid_brush, logical_w, logical_h, ox, oy, max_r, raw_t); }

	ID2D1Factory_Release(factory);
	return true;
}
