#include "tm_app.h"
#include "tm_theme.h"

#include <string.h>

typedef struct ChartPlotSpec {
	XentRect  box;
	float     vmax;
	XentColor accent;
	bool      fill_area;
	bool      dashed;
	float     stroke_w;
} ChartPlotSpec;

static XentColor color_alpha(XentColor c, uint8_t a) { return xent_color_rgba(c.r, c.g, c.b, a); }

static float     clamp_val(float v, float vmax) { return v < 0.0f ? 0.0f : v > vmax ? vmax : v; }

static void      draw_grid(XentDlBuilder *b, XentRect box, int cols, int rows, int scroll_step, XentColor line_col) {
	float cw  = cols > 0 ? box.w / ( float ) cols : 0.0f;
	float off = cols > 0 ? (cw / 5.0f) * ( float ) (scroll_step % 5) : 0.0f;
	for (int i = 1; i <= cols; i++) {
		float x = box.x + ( float ) i * cw - off;
		if (x <= box.x + 1.0f || x >= box.x + box.w - 1.0f) continue;
		xent_dl_strokeline(b, x, box.y, x, box.y + box.h, line_col, 1.0f, XENT_STROKE_CAP_FLAT);
	}
	for (int r = 1; r < rows; r++) {
		float y = box.y + (box.h * ( float ) r) / ( float ) rows;
		xent_dl_strokeline(b, box.x, y, box.x + box.w, y, line_col, 1.0f, XENT_STROKE_CAP_FLAT);
	}
}

static void draw_area_fill(XentDlBuilder *b, ChartPlotSpec const *sp, float const *vals, int count) {
	float    dx = sp->box.w / ( float ) (count - 1);
	uint32_t ap = xent_dl_pathbegin(b);
	xent_dl_pathmove(b, sp->box.x, sp->box.y + sp->box.h);
	for (int i = 0; i < count; i++) {
		float v = clamp_val(vals [i], sp->vmax);
		float y = sp->box.y + sp->box.h - (v / sp->vmax) * (sp->box.h - 2.0f);
		xent_dl_pathline(b, sp->box.x + ( float ) i * dx, y);
	}
	xent_dl_pathline(b, sp->box.x + sp->box.w, sp->box.y + sp->box.h);
	xent_dl_pathclose(b);
	XentLinearGrad grad = {
	  sp->box.x,
	  sp->box.y,
	  sp->box.x,
	  sp->box.y + sp->box.h,
	  0.0f,
	  1.0f,
	  color_alpha(sp->accent, 96),
	  color_alpha(sp->accent, 28),
	};
	xent_dl_fillpathgrad(b, ap, XENT_FILL_NONZERO, &grad);
}

static uint32_t series_path(XentDlBuilder *b, ChartPlotSpec const *sp, float const *vals, int count) {
	float    dx = sp->box.w / ( float ) (count - 1);
	uint32_t lp = xent_dl_pathbegin(b);
	for (int i = 0; i < count; i++) {
		float v = clamp_val(vals [i], sp->vmax);
		float x = sp->box.x + ( float ) i * dx;
		float y = sp->box.y + sp->box.h - (v / sp->vmax) * (sp->box.h - 2.0f);
		if (i == 0) xent_dl_pathmove(b, x, y);
		else xent_dl_pathline(b, x, y);
	}
	return lp;
}

static void draw_series_area(XentDlBuilder *b, ChartPlotSpec const *sp, float const *vals, int count) {
	if (!vals || count < 2 || sp->box.w <= 2.0f || sp->box.h <= 2.0f) return;
	if (sp->fill_area) draw_area_fill(b, sp, vals, count);
	uint32_t        lp       = series_path(b, sp, vals, count);
	float const     dash [2] = {5.0f, 3.0f};
	XentStrokeStyle ss       = {
	  .width     = sp->stroke_w,
	  .start_cap = XENT_STROKE_CAP_ROUND,
	  .end_cap   = XENT_STROKE_CAP_ROUND,
	  .join      = XENT_STROKE_JOIN_ROUND,
	  .dashes    = sp->dashed ? dash : NULL,
	  .ndash     = sp->dashed ? 2u : 0u,
	};
	xent_dl_strokepath(b, lp, &ss, sp->accent);
}

static float calc_max_scale(float const *v1, float const *v2, int count) {
	float mx = 100.0f;
	for (int i = 0; i < count; i++) {
		float a = v1 ? v1 [i] : 0.0f;
		float b = v2 ? v2 [i] : 0.0f;
		if (a > mx) mx = a;
		if (b > mx) mx = b;
	}
	return mx;
}

XentDl *
tm_chart_sparkline(float const *vals, float const *vals2, int count, XentColor accent, float w, float h, bool dark) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	XentRect  box  = {0.5f, 0.5f, w - 1.0f, h - 1.0f};
	XentColor bg   = dark ? xent_color_rgba(0x1b, 0x1b, 0x1f, 0xff) : xent_color_rgba(0xff, 0xff, 0xff, 0xff);
	float     vmax = vals2 ? calc_max_scale(vals, vals2, count) : 100.0f;
	xent_dl_fillrect(b, box, bg);
	draw_series_area(b, &(ChartPlotSpec) {box, vmax, accent, true, false, 1.2f}, vals, count);
	if (vals2) draw_series_area(b, &(ChartPlotSpec) {box, vmax, accent, false, true, 1.0f}, vals2, count);
	xent_dl_strokerect(b, box, color_alpha(accent, 140), 1.0f);
	return xent_dl_end(b);
}

XentDl *tm_chart_scaled(
  float const *vals, float const *vals2, int count, XentColor accent, float w, float h, uint64_t seq, bool dark,
  float vmax
) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	XentRect  box  = {0.5f, 0.5f, w - 1.0f, h - 1.0f};
	XentColor bg   = dark ? xent_color_rgba(0x18, 0x18, 0x1c, 0xff) : xent_color_rgba(0xff, 0xff, 0xff, 0xff);
	XentColor grid = color_alpha(accent, dark ? 34 : 36);
	if (vmax <= 0.0f) vmax = 1.0f;

	xent_dl_fillrect(b, box, bg);
	draw_grid(b, box, 10, 6, ( int ) seq, grid);
	draw_series_area(b, &(ChartPlotSpec) {box, vmax, accent, true, false, 1.6f}, vals, count);
	if (vals2) draw_series_area(b, &(ChartPlotSpec) {box, vmax, accent, false, true, 1.4f}, vals2, count);
	xent_dl_strokerect(b, box, color_alpha(accent, 180), 1.0f);
	return xent_dl_end(b);
}

XentDl *tm_chart_main(
  float const *vals, float const *vals2, int count, XentColor accent, float w, float h, uint64_t seq, bool dark,
  bool dashed2
) {
	float vmax = dashed2 ? calc_max_scale(vals, vals2, count) : 100.0f;
	return tm_chart_scaled(vals, dashed2 ? vals2 : NULL, count, accent, w, h, seq, dark, vmax);
}

static int grid_cols_for_logical(uint32_t n) {
	static int const k_cols [21] = {1, 1, 2, 2, 2, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5};
	return n <= 20u ? k_cols [n] : 8;
}

XentDl *tm_chart_cpu_grid(TmPerfCpu const *cpu, XentColor accent, float w, float h, uint64_t seq, bool dark) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	uint32_t  n    = cpu->logical ? cpu->logical : 1u;
	int       cols = grid_cols_for_logical(n);
	int       rows = ( int ) ((n + ( uint32_t ) cols - 1u) / ( uint32_t ) cols);
	float     cw   = (w - 6.0f * ( float ) (cols - 1)) / ( float ) cols;
	float     ch   = (h - 6.0f * ( float ) (rows - 1)) / ( float ) rows;
	XentColor bg   = dark ? xent_color_rgba(0x18, 0x18, 0x1c, 0xff) : xent_color_rgba(0xff, 0xff, 0xff, 0xff);
	XentColor grid = color_alpha(accent, dark ? 30 : 32);

	for (uint32_t i = 0; i < n; i++) {
		int      r   = ( int ) (i / ( uint32_t ) cols);
		int      c   = ( int ) (i % ( uint32_t ) cols);
		XentRect box = {( float ) c * (cw + 6.0f) + 0.5f, ( float ) r * (ch + 6.0f) + 0.5f, cw - 1.0f, ch - 1.0f};
		xent_dl_fillrect(b, box, bg);
		draw_grid(b, box, 4, 4, ( int ) seq, grid);
		draw_series_area(b, &(ChartPlotSpec) {box, 100.0f, accent, true, false, 1.3f}, cpu->core_hist [i], TM_HIST_LEN);
		xent_dl_strokerect(b, box, color_alpha(accent, 175), 1.0f);
	}
	return xent_dl_end(b);
}
