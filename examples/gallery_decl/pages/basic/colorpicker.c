#include "gallery.h"

static char const *color_text(XtkUi *ui, unsigned rgba) {
	return xtk_fmt(ui, "#%02X%02X%02X%02X", rgba >> 24, (rgba >> 16) & 0xffu, (rgba >> 8) & 0xffu, rgba & 0xffu);
}

static XtkEl *color_example(XtkUi *ui, char const *caption, unsigned rgba, bool alpha, int tag) {
	return example(
	  ui, caption,
	  demo_card(
		ui,
		xtk_color_picker(ui, (XtkColorPickerDesc) {.color = (XtkColor) {rgba}, .alpha = alpha, .change = xtk_msg(tag)}),
		color_text(ui, rgba), NULL
	  )
	);
}

XtkEl *page_color_picker(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "ColorPicker",
		  "A spectrum, a hue slider and channel inputs. Drag in the spectrum or type a value; the color updates live."
		),
		color_example(ui, "A ColorPicker without alpha.", m->color_pick, false, MSG_COLOR_PICKER),
		color_example(ui, "With the alpha channel enabled.", m->color_alpha, true, MSG_COLOR_ALPHA),
		example(
		  ui, "Ring spectrum, PreviousColor, Hue range (180..300), More button, and section visibility.",
		  demo_card(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 12},
			  xtk_kids(
				xtk_row(
				  ui, (XtkStackDesc) {.gap = 16, .wrap = true},
				  xtk_kids(
					xtk_checkbox(
					  ui, "Box shape",
					  (XtkToggleDesc) {.checked = m->color_box_shape, .change = xtk_msg(MSG_COLOR_RING_SHAPE)}
					),
					xtk_checkbox(
					  ui, "Hide spectrum",
					  (XtkToggleDesc) {.checked = m->color_hide_spec, .change = xtk_msg(MSG_COLOR_HIDE_SPEC)}
					)
				  )
				),
				xtk_color_picker(
				  ui,
				  (XtkColorPickerDesc) {
					.color              = (XtkColor) {m->color_ring},
					.previous_color     = (XtkColor) {0x10b981ffu},
					.has_previous_color = true,
					.morebutton         = true,
					.hide_spectrum      = m->color_hide_spec,
					.hide_channel_input = true,
					.shape              = m->color_box_shape ? XTK_SPECTRUM_BOX : XTK_SPECTRUM_RING,
					.spectrum           = XTK_SPECTRUM_HUE_VALUE,
					.min_hue            = 180,
					.max_hue            = 300,
					.change             = xtk_msg(MSG_COLOR_RING)}
				)
			  )
			),
			color_text(ui, m->color_ring), NULL
		  )
		)
	  )
	);
}
