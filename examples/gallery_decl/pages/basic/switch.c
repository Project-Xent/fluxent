#include "gallery.h"

XtkEl *page_toggle(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "ToggleSwitch", "Use a ToggleSwitch for binary on/off settings that take effect immediately."),
		example(
		  ui, "A simple ToggleSwitch.",
		  demo_card(
			ui, xtk_switch(ui, (XtkToggleDesc) {.checked = m->light_on, .change = xtk_msg(MSG_LIGHT)}),
			m->light_on ? "The lights are on." : "The lights are off.", NULL
		  )
		),
		example(
		  ui, "A ToggleSwitch with custom Header, OnContent, and OffContent.",
		  demo_card(
			ui,
			xtk_switch(
			  ui,
			  (XtkToggleDesc) {
				.checked     = m->work_on,
				.header      = "Toggle work",
				.on_content  = "Working",
				.off_content = "Do work",
				.change      = xtk_msg(MSG_TOGGLESWITCH_CUSTOM),
			  }
			),
			m->work_on ? "Working" : "Do work", NULL
		  )
		)
	  )
	);
}
