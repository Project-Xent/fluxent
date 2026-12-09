#include "gallery.h"

static char const *stretch_label(int stretch) {
	switch (stretch) {
	case XTK_STRETCH_NONE            : return "None";
	case XTK_STRETCH_FILL            : return "Fill";
	case XTK_STRETCH_UNIFORM         : return "Uniform";
	case XTK_STRETCH_UNIFORM_TO_FILL : return "UniformToFill";
	default                          : return "Uniform";
	}
}

static XtkEl *shape_tile(XtkUi *ui, char const *label, XtkEl *shape) {
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 6, .align = XENT_FLEX_ALIGN_CENTER
    },
	  xtk_kids(
		xtk_card(
		  ui, (XtkStackDesc) {.padding = {8, 8, 8, 8}, .align = XENT_FLEX_ALIGN_CENTER},
		  xtk_kids(xtk_sized(shape, 120.0f, 84.0f))
		),
		xtk_text(ui, label, (XtkTextDesc) {.size = 12})
	  )
	);
}

static XentDl *build_canvas_dl(void) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	XentColor const      navy  = xent_color_rgba(0x0f, 0x17, 0x2a, 0xff);
	XentColor const      royal = xent_color_rgba(0x1e, 0x3a, 0x8a, 0xff);
	XentColor const      cyan  = xent_color_rgba(0x38, 0xbd, 0xf8, 0xff);
	XentColor const      plum  = xent_color_rgba(0xa8, 0x55, 0xf7, 0xff);
	XentLinearGrad const bg    = {0.0f, 0.0f, 360.0f, 160.0f, 0.0f, 1.0f, navy, royal};
	xent_dl_fillrrect(b, (XentRect) {0.0f, 0.0f, 360.0f, 160.0f}, 12.0f, navy);
	xent_dl_fillrectgrad(b, (XentRect) {12.0f, 12.0f, 336.0f, 136.0f}, &bg);
	uint32_t p = xent_dl_pathbegin(b);
	xent_dl_pathmove(b, 28.0f, 120.0f);
	xent_dl_pathcubic(b, 76.0f, 22.0f, 136.0f, 22.0f, 184.0f, 92.0f);
	xent_dl_patharc(b, 48.0f, 48.0f, 0.0f, false, true, 284.0f, 92.0f);
	xent_dl_pathline(b, 326.0f, 44.0f);
	XentLinearGrad const  wave     = {28.0f, 32.0f, 326.0f, 120.0f, 0.0f, 1.0f, cyan, plum};
	float const           dash [2] = {8.0f, 5.0f};
	XentStrokeStyle const ss = {.width = 3.5f, .start_cap = XENT_STROKE_CAP_ROUND, .end_cap = XENT_STROKE_CAP_ROUND};
	xent_dl_strokepathgrad(b, p, &ss, &wave);
	uint32_t q = xent_dl_pathbegin(b);
	xent_dl_pathmove(b, 220.0f, 126.0f);
	xent_dl_pathquad(b, 276.0f, 102.0f, 332.0f, 126.0f);
	XentStrokeStyle const ds = {.width = 2.0f, .dash_cap = XENT_STROKE_CAP_ROUND, .dashes = dash, .ndash = 2u};
	xent_dl_strokepath(b, q, &ds, xent_color_rgba(0xfb, 0xbf, 0x24, 0xff));
	xent_dl_fillellipse(b, (XentRect) {22.0f, 114.0f, 12.0f, 12.0f}, cyan);
	xent_dl_fillellipse(b, (XentRect) {320.0f, 38.0f, 12.0f, 12.0f}, plum);
	xent_dl_drawtext(
	  b, (XentRect) {24.0f, 20.0f, 240.0f, 24.0f}, "Canvas XentDl Path + Gradient", 13.0f, 600u,
	  xent_color_rgba(0xf8, 0xfa, 0xfc, 0xff)
	);
	return xent_dl_end(b);
}

XtkEl *page_shapes(XtkUi *ui, Model const *m) {
	static XentLinearGrad const kFillGrad = {
	  0.0f, 0.0f, 120.0f, 84.0f, 0.0f, 1.0f, {0x0e, 0xa5, 0xe9, 0xff},
            {0x63, 0x66, 0xf1, 0xff}
    };
	static XentLinearGrad const kStrokeGrad = {
	  0.0f, 0.0f, 120.0f, 84.0f, 0.0f, 1.0f, {0xf9, 0x73, 0x16, 0xff},
            {0xec, 0x48, 0x99, 0xff}
    };
	static float const     kDashes [2] = {6.0f, 4.0f};
	static XentPoint const kWave [5]   = {
	  {8,   60},
      {32,  16},
      {60,  62},
      {88,  18},
      {112, 48}
    };
	static XentPoint const kStar [5] = {
	  {50, 4 },
      {80, 82},
      {6,  32},
      {94, 32},
      {20, 82}
    };
	XtkStretch st        = ( XtkStretch ) m->shape_stretch;
	bool       sn        = st == XTK_STRETCH_NONE;
	XentDl    *dl        = build_canvas_dl();
	XtkEl     *canvas_el = xtk_sized(xtk_canvas(ui, (XtkCanvasDesc) {.dl = dl}, NULL), 360.0f, 160.0f);
	if (dl) xent_dl_free(dl);

	XtkEl *btns [5];
	for (int i = 0; i < 4; i++) {
		btns [i] = xtk_button(
		  ui, stretch_label(i),
		  (XtkButtonDesc) {
			.style = i == m->shape_stretch ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD,
			.click = xtk_msg_i(MSG_SHAPE_STRETCH, i)}
		);
	}
	btns [4] = XTK_END;
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(
		page_header(
		  ui, "Shapes & Canvas",
		  "WinUI vector shapes (Rectangle, Ellipse, Line, Polyline, Polygon, Path) sharing XentDl geometry & "
		  "gradients, plus an open Canvas recording surface."
		),
		example(
		  ui, "Standard vector shapes with shared Stretch mode.",
		  xtk_column(
			ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_STRETCH},
			xtk_kids(
			  xtk_row(ui, (XtkStackDesc) {.gap = 8, .wrap = XENT_FLEX_WRAP}, btns),
			  xtk_row(
				ui, (XtkStackDesc) {.gap = 16, .wrap = XENT_FLEX_WRAP},
				xtk_kids(
				  shape_tile(
					ui, "Rectangle",
					xtk_rectangle(
					  ui,
					  (XtkRectDesc) {
						.style = {.fill_grad = &kFillGrad, .stroke = {0xffffffffu}, .stroke_width = 2.0f},
						.rx    = 14.0f,
						.ry    = 14.0f}
					)
				  ),
				  shape_tile(
					ui, "Ellipse",
					xtk_ellipse(
					  ui,
					  (XtkEllipseDesc) {
						.style
	                    = {.fill = {0x10b981ccu}, .stroke_grad = &kStrokeGrad, .stroke_width = 3.0f, .stretch = st, .stretch_none = sn}}
					)
				  ),
				  shape_tile(
					ui, "Line (dashed)",
					xtk_line(
					  ui,
					  (XtkLineDesc) {
						.style
	                    = {.stroke = {0xf59e0bffu}, .stroke_width = 3.5f, .start_cap = XTK_CAP_ROUND, .end_cap = XTK_CAP_ROUND, .dash_cap = XTK_CAP_ROUND, .dashes = kDashes, .ndash = 2u, .stretch = st, .stretch_none = sn},
						.x1 = 8.0f,
						.y1 = 64.0f,
						.x2 = 110.0f,
						.y2 = 16.0f}
					)
				  ),
				  shape_tile(
					ui, "Polyline",
					xtk_polyline(
					  ui,
					  (XtkPolyDesc) {
						.style
	                    = {.stroke = {0x38bdf8ffu}, .stroke_width = 3.0f, .line_join = XTK_JOIN_ROUND, .stretch = st, .stretch_none = sn},
						.points = kWave,
						.npoint = 5u}
					)
				  ),
				  shape_tile(
					ui, "Polygon (EvenOdd)",
					xtk_polygon(
					  ui,
					  (XtkPolyDesc) {
						.style
	                    = {.fill = {0xa855f7b0u}, .stroke = {0xe879f9ffu}, .stroke_width = 2.0f, .line_join = XTK_JOIN_MITER, .stretch = st, .stretch_none = sn},
						.points    = kStar,
						.npoint    = 5u,
						.fill_rule = XTK_FILL_EVENODD}
					)
				  ),
				  shape_tile(
					ui, "Path (SVG)",
					xtk_path(
					  ui, "F1 M 12 48 C 28 8, 60 8, 60 40 C 60 72, 92 72, 108 32",
					  (XtkPathDesc) {
						.style
	                    = {.fill_grad = &kFillGrad, .stroke = {0xf43f5effu}, .stroke_width = 2.5f, .stretch = st, .stretch_none = sn}}
					)
				  )
				)
			  ),
			  xtk_text(
				ui, xtk_fmt(ui, "Active Stretch: %s", stretch_label(m->shape_stretch)), (XtkTextDesc) {.size = 13}
			  )
			)
		  )
		),
		example(ui, "Canvas surface recording custom XentDl commands.", canvas_el)
	  )
	);
}
