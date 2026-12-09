#ifndef FLUX_THEME_RIPPLE_H
#define FLUX_THEME_RIPPLE_H

#include "fluxent/flux_types.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
	#define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#endif

typedef struct ID2D1DeviceContext   ID2D1DeviceContext;
typedef struct ID2D1SolidColorBrush ID2D1SolidColorBrush;
typedef struct ID2D1Bitmap          ID2D1Bitmap;
typedef struct ID2D1BitmapBrush     ID2D1BitmapBrush;

typedef struct FluxThemeRipple {
	bool              active;
	float             origin_x;
	float             origin_y;
	double            start_time;
	double            duration;
	bool              to_dark;
	FluxColor         accent;
	uint8_t          *bgra;
	uint32_t          phys_w;
	uint32_t          phys_h;
	void             *device_key;
	ID2D1Bitmap      *bitmap;
	ID2D1BitmapBrush *brush;
} FluxThemeRipple;

void flux_themeripple_reset(FluxThemeRipple *r);

bool flux_themeripple_active(FluxThemeRipple const *r);

void flux_themeripple_start(
  FluxThemeRipple *r, HWND hwnd, FluxSize logical_size, float origin_x, float origin_y, bool to_dark, FluxColor accent,
  double now_s
);

bool flux_themeripple_paint(
  FluxThemeRipple *r, ID2D1DeviceContext *dc, ID2D1SolidColorBrush *solid_brush, float logical_w, float logical_h,
  double now_s, bool animations_enabled
);

#endif
