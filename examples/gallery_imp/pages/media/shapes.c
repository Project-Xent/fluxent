#include "app.h"

static char const *stretch_label(int stretch) {
	switch (stretch) {
	case XTK_STRETCH_NONE            : return "None";
	case XTK_STRETCH_FILL            : return "Fill";
	case XTK_STRETCH_UNIFORM         : return "Uniform";
	case XTK_STRETCH_UNIFORM_TO_FILL : return "UniformToFill";
	default                          : return "Uniform";
	}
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

static XtkNodeRef tile_col(PageBuild *b, XtkNodeRef row, char const *label) {
	XtkNodeRef col  = xtk_ref_local(ui_column(b->txn, row, 6.0f, XENT_FLEX_ALIGN_CENTER));
	XtkNodeRef card = xtk_ref_local(ui_card(b->txn, col, 0.0f, XENT_FLEX_ALIGN_CENTER, 8.0f));
	ui_text(b->txn, col, label, 12.0f, FLUX_FONT_REGULAR);
	return card;
}

static void shapes_sync(GalleryApp *g) {
	XtkStretch st = ( XtkStretch ) g->model.shape_stretch;
	for (int i = 0; i < 5; i++) {
		XtkCtrl c = g->live_extra [i];
		if (c != XTK_CTRL_INVALID)
			xtk_ctrl_setenum(&g->scene, c, XTK_PROP_SHAPE_STRETCH, ( uint32_t ) st, (XtkChangeStamp) {0});
	}
	for (int i = 0; i < 4; i++) {
		XtkCtrl c = g->live_extra [5 + i];
		if (c != XTK_CTRL_INVALID)
			xtk_button_setstyle(
			  &g->scene, c, i == g->model.shape_stretch ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD, (XtkChangeStamp) {0}
			);
	}
	gallery_settext(
	  g, g->live_output [MSG_SHAPE_STRETCH], gallery_fmt(g, "Active Stretch: %s", stretch_label(g->model.shape_stretch))
	);
}

static XtkLocalId add_demo_shapes(PageBuild *b, XtkNodeRef row, XtkStretch st) {
	static XentLinearGrad const kFillGrad = {
	  0.0f, 0.0f, 120.0f, 84.0f, 0.0f, 1.0f, {0x0e, 0xa5, 0xe9, 0xff},
            {0x63, 0x66, 0xf1, 0xff}
    };
	static XentPoint const kWave [5] = {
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
	static float const kDashes [2] = {6.0f, 4.0f};
	XtkLocalId         rect        = xtk_rectangle_create(
	  b->txn, tile_col(b, row, "Rectangle"),
	  &(XtkRectProps) {
		.set         = XTK_RECTANGLE_W_MASK
	                 | XTK_RECTANGLE_H_MASK
	                 | XTK_RECTANGLE_RX_MASK
	                 | XTK_RECTANGLE_RY_MASK
	                 | XTK_RECTANGLE_STROKE_MASK
	                 | XTK_RECTANGLE_STROKEWIDTH_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.rx          = 14.0f,
		.ry          = 14.0f,
		.stroke      = {0xffffffffu},
		.strokewidth = 2.0f}
	);
	xtk_txn_setbytes(
	  b->txn, xtk_ref_local(rect), XTK_PROP_SHAPE_FILL_GRAD, &kFillGrad, sizeof(kFillGrad), (XtkChangeStamp) {0}
	);

	XtkLocalId ellipse = xtk_ellipse_create(
	  b->txn, tile_col(b, row, "Ellipse"),
	  &(XtkShapeProps) {
		.set         = XTK_SHAPE_W_MASK
	                 | XTK_SHAPE_H_MASK
	                 | XTK_SHAPE_FILL_MASK
	                 | XTK_SHAPE_STROKE_MASK
	                 | XTK_SHAPE_STROKEWIDTH_MASK
	                 | XTK_SHAPE_STRETCH_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.fill        = {0x10b981ccu},
		.stroke      = {0xf97316ffu},
		.strokewidth = 3.0f,
		.stretch     = st}
	);
	XtkLocalId line = xtk_line_create(
	  b->txn, tile_col(b, row, "Line"),
	  &(XtkLineProps) {
		.set         = XTK_LINE_W_MASK
	                 | XTK_LINE_H_MASK
	                 | XTK_LINE_STROKE_MASK
	                 | XTK_LINE_STROKEWIDTH_MASK
	                 | XTK_LINE_STARTCAP_MASK
	                 | XTK_LINE_ENDCAP_MASK
	                 | XTK_LINE_X1_MASK
	                 | XTK_LINE_Y1_MASK
	                 | XTK_LINE_X2_MASK
	                 | XTK_LINE_Y2_MASK
	                 | XTK_LINE_STRETCH_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.stroke      = {0xf59e0bffu},
		.strokewidth = 3.5f,
		.startcap    = XTK_CAP_ROUND,
		.endcap      = XTK_CAP_ROUND,
		.x1          = 8.0f,
		.y1          = 64.0f,
		.x2          = 110.0f,
		.y2          = 16.0f,
		.stretch     = st}
	);
	xtk_txn_setbytes(
	  b->txn, xtk_ref_local(line), XTK_PROP_STROKE_DASH_ARRAY, kDashes, sizeof(kDashes), (XtkChangeStamp) {0}
	);
	XtkLocalId polyline = xtk_polyline_create(
	  b->txn, tile_col(b, row, "Polyline"),
	  &(XtkPolyProps) {
		.set         = XTK_POLY_W_MASK
	                 | XTK_POLY_H_MASK
	                 | XTK_POLY_STROKE_MASK
	                 | XTK_POLY_STROKEWIDTH_MASK
	                 | XTK_POLY_LINEJOIN_MASK
	                 | XTK_POLY_STRETCH_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.stroke      = {0x38bdf8ffu},
		.strokewidth = 3.0f,
		.linejoin    = XTK_JOIN_ROUND,
		.stretch     = st}
	);
	xtk_txn_setbytes(
	  b->txn, xtk_ref_local(polyline), XTK_PROP_SHAPE_POINTS, kWave, sizeof(kWave), (XtkChangeStamp) {0}
	);
	XtkLocalId poly = xtk_polygon_create(
	  b->txn, tile_col(b, row, "Polygon"),
	  &(XtkPolyProps) {
		.set         = XTK_POLY_W_MASK
	                 | XTK_POLY_H_MASK
	                 | XTK_POLY_FILL_MASK
	                 | XTK_POLY_STROKE_MASK
	                 | XTK_POLY_STROKEWIDTH_MASK
	                 | XTK_POLY_FILLRULE_MASK
	                 | XTK_POLY_STRETCH_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.fill        = {0xa855f7b0u},
		.stroke      = {0xe879f9ffu},
		.strokewidth = 2.0f,
		.fillrule    = XTK_FILL_EVENODD,
		.stretch     = st}
	);
	xtk_txn_setbytes(b->txn, xtk_ref_local(poly), XTK_PROP_SHAPE_POINTS, kStar, sizeof(kStar), (XtkChangeStamp) {0});
	XtkLocalId path = xtk_path_create(
	  b->txn, tile_col(b, row, "Path"),
	  &(XtkPathProps) {
		.set         = XTK_PATH_W_MASK
	                 | XTK_PATH_H_MASK
	                 | XTK_PATH_STROKE_MASK
	                 | XTK_PATH_STROKEWIDTH_MASK
	                 | XTK_PATH_STRETCH_MASK
	                 | XTK_PATH_DATA_MASK,
		.w           = 120.0f,
		.h           = 84.0f,
		.stroke      = {0xf43f5effu},
		.strokewidth = 2.5f,
		.stretch     = st,
		.data        = "F1 M 12 48 C 28 8, 60 8, 60 40 C 60 72, 92 72, 108 32"}
	);
	xtk_txn_setbytes(
	  b->txn, xtk_ref_local(path), XTK_PROP_SHAPE_FILL_GRAD, &kFillGrad, sizeof(kFillGrad), (XtkChangeStamp) {0}
	);
	page_keepx(b, 0, ellipse);
	page_keepx(b, 1, line);
	page_keepx(b, 2, polyline);
	page_keepx(b, 3, poly);
	page_keepx(b, 4, path);
	return path;
}

bool page_shapes_build(PageBuild *b) {
	page_sync(b, shapes_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "Shapes & Canvas",
	  "WinUI vector shapes sharing the XentDl path base, plus an open Canvas command list surface."
	);
	XtkNodeRef col  = xtk_ref_local(ui_column(
	  b->txn, page_example(b, parent, "Standard shapes with live Stretch mode."), 12.0f, XENT_FLEX_ALIGN_STRETCH
	));
	XtkNodeRef btns = xtk_ref_local(ui_row(b->txn, col, 8.0f, true));
	for (int i = 0; i < 4; i++) page_keepx(b, 5 + i, page_button(b, btns, stretch_label(i), MSG_SHAPE_STRETCH, i));
	XtkNodeRef row = xtk_ref_local(ui_row(b->txn, col, 16.0f, true));
	( void ) add_demo_shapes(b, row, ( XtkStretch ) b->app->model.shape_stretch);
	page_keepout(
	  b, MSG_SHAPE_STRETCH,
	  page_note(b, col, gallery_fmt(b->app, "Active Stretch: %s", stretch_label(b->app->model.shape_stretch)))
	);
	XtkLocalId canvas = xtk_canvas_create(
	  b->txn, page_example(b, parent, "Canvas surface recording XentDl commands."),
	  &(XtkLayoutProps) {.set = XTK_LAYOUT_W_MASK | XTK_LAYOUT_H_MASK, .w = 360.0f, .h = 160.0f}
	);
	XentDl *dl = build_canvas_dl();
	if (dl) {
		xtk_txn_setdl(b->txn, xtk_ref_local(canvas), dl, (XtkChangeStamp) {0});
		xent_dl_free(dl);
	}
	return true;
}
