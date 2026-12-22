#include "gallery.h"

XtkEl *page_tooltip(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "ToolTip", "Attach a tooltip to any element with xtk_tooltip; it shows after a short hover."),
		example(
		  ui, "A Button with a ToolTip.",
		  xtk_card(
			ui, (XtkStackDesc) {0},
			xtk_kids(xtk_row(
			  ui, (XtkStackDesc) {.gap = 8, .align = XENT_FLEX_ALIGN_CENTER, .wrap = XENT_FLEX_WRAP},
			  xtk_kids(
				xtk_tooltip(ui, xtk_button(ui, "Hover me", (XtkButtonDesc) {0}), "A simple ToolTip on a Button"),
				xtk_tooltip(
				  ui,
				  xtk_automation(
					ui, xtk_button(ui, NULL, (XtkButtonDesc) {.icon = "Save"}), &(XtkAutomation) {.name = "Save"}
				  ),
				  "Icon-only buttons especially need one"
				)
			  )
			))
		  )
		),
		example(
		  ui, "ToolTip with custom Placement, Offset, PlacementTarget, and Opened/Closed events.",
		  demo_card(
			ui,
			xtk_row(
			  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_CENTER},
			  xtk_kids(
				xtk_tooltip_ex(
				  ui, xtk_button(ui, "Hover (points to target)", (XtkButtonDesc) {0}),
				  "Below the pointer, or below [Anchor] on keyboard focus",
				  (XtkTooltipDesc) {
					.placement = XTK_FLYOUT_PLACE_BOTTOM,
					.offset_x  = 12.0f,
					.offset_y  = 6.0f,
					.target_id = "tip-anchor",
					.opened    = xtk_msg(MSG_TOOLTIP_EVT),
					.closed    = xtk_msg(MSG_TOOLTIP_EVT),
				  }
				),
				xtk_automation(
				  ui, xtk_text(ui, "[Anchor]", (XtkTextDesc) {.weight = FLUX_FONT_SEMI_BOLD}),
				  &(XtkAutomation) {.id = "tip-anchor"}
				)
			  )
			),
			xtk_fmt(ui, "Opened/Closed events: %d", m->tooltip_evts), NULL
		  )
		)
	  )
	);
}
