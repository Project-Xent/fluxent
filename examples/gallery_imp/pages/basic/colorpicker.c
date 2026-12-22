#include "app.h"

static char const *color_text(GalleryApp *g, unsigned rgba) {
	return gallery_fmt(g, "#%02X%02X%02X%02X", rgba >> 24, (rgba >> 16) & 0xffu, (rgba >> 8) & 0xffu, rgba & 0xffu);
}

static void color_sync(GalleryApp *g) {
	if (g->live_control [MSG_COLOR_RING] != XTK_CTRL_INVALID) {
		XtkCtrl ctrl = g->live_control [MSG_COLOR_RING];
		xtk_colorpicker_setspectrumshape(
		  &g->scene, ctrl, g->model.color_box_shape ? XTK_SPECTRUM_BOX : XTK_SPECTRUM_RING, (XtkChangeStamp) {0}
		);
		xtk_colorpicker_setspectrumvis(&g->scene, ctrl, !g->model.color_hide_spec, (XtkChangeStamp) {0});
	}
	gallery_settext(g, g->live_output [MSG_COLOR_PICKER], color_text(g, g->model.color_pick));
	gallery_settext(g, g->live_output [MSG_COLOR_ALPHA], color_text(g, g->model.color_alpha));
	gallery_settext(g, g->live_output [MSG_COLOR_RING], color_text(g, g->model.color_ring));
}

static void color_example(PageBuild *b, XtkNodeRef parent, char const *caption, unsigned rgba, bool alpha, int tag) {
	PageDemo   demo   = page_demo(b, page_example(b, parent, caption));
	XtkLocalId picker = xtk_colorpicker_create(
	  b->txn, demo.items,
	  &(XtkColorPickerProps) {
		.set   = XTK_COLORPICKER_COLOR_MASK | XTK_COLORPICKER_ALPHA_MASK,
		.color = (XtkColor) {rgba},
		.alpha = alpha,
	  }
	);
	xtk_colorpicker_onvalue(b->txn, xtk_ref_local(picker), page_post, page_bind(b, tag));
	page_keepout(b, tag, page_output(b, demo.row, color_text(b->app, rgba)));
}

bool page_color_picker_build(PageBuild *b) {
	page_sync(b, color_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "ColorPicker",
	  "A spectrum, a hue slider and channel inputs. Drag in the spectrum or type a value; the color updates live."
	);
	color_example(b, parent, "A ColorPicker without alpha.", m->color_pick, false, MSG_COLOR_PICKER);
	color_example(b, parent, "With the alpha channel enabled.", m->color_alpha, true, MSG_COLOR_ALPHA);
	{
		PageDemo demo = page_demo(
		  b, page_example(
			   b, parent, "Ring spectrum, PreviousColor, Hue range (180..300), More button, and section visibility."
			 )
		);
		XtkLocalId col = ui_column(b->txn, demo.items, 12.0f, XENT_FLEX_ALIGN_START);
		XtkLocalId row = ui_row(b->txn, xtk_ref_local(col), 16.0f, true);
		page_checkbox(b, xtk_ref_local(row), "Box shape", m->color_box_shape, MSG_COLOR_RING_SHAPE);
		page_checkbox(b, xtk_ref_local(row), "Hide spectrum", m->color_hide_spec, MSG_COLOR_HIDE_SPEC);
		XtkLocalId picker = xtk_colorpicker_create(
		  b->txn, xtk_ref_local(col),
		  &(XtkColorPickerProps) {
			.set             = XTK_COLORPICKER_COLOR_MASK
		                     | XTK_COLORPICKER_PREVCOLOR_MASK
		                     | XTK_COLORPICKER_HASPREVCOLOR_MASK
		                     | XTK_COLORPICKER_MOREBUTTON_MASK
		                     | XTK_COLORPICKER_SPECTRUMVIS_MASK
		                     | XTK_COLORPICKER_CHANNELINPUTVIS_MASK
		                     | XTK_COLORPICKER_SPECTRUMSHAPE_MASK
		                     | XTK_COLORPICKER_SPECTRUM_MASK
		                     | XTK_COLORPICKER_MINHUE_MASK
		                     | XTK_COLORPICKER_MAXHUE_MASK,
			.color           = (XtkColor) {m->color_ring},
			.prevcolor       = (XtkColor) {0x10b981ffu},
			.hasprevcolor    = true,
			.morebutton      = true,
			.spectrumvis     = !m->color_hide_spec,
			.channelinputvis = false,
			.spectrumshape   = m->color_box_shape ? XTK_SPECTRUM_BOX : XTK_SPECTRUM_RING,
			.spectrum        = XTK_SPECTRUM_HUE_VALUE,
			.minhue          = 180,
			.maxhue          = 300}
		);
		page_keep(b, MSG_COLOR_RING, picker);
		xtk_colorpicker_onvalue(b->txn, xtk_ref_local(picker), page_post, page_bind(b, MSG_COLOR_RING));
		page_keepout(b, MSG_COLOR_RING, page_output(b, demo.row, color_text(b->app, m->color_ring)));
	}
	return true;
}
