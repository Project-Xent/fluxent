#include "gallery.h"
#include <math.h>

XtkEl *page_numberbox(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "NumberBox", "Use a NumberBox for numeric input with spin buttons, wheel, and keyboard support."
		),
		example(
		  ui, "A NumberBox that evaluates expressions.",
		  demo_card(
			ui,
			xtk_number(
			  ui,
			  (XtkNumberDesc) {
				.header = "Enter an expression:", .value = NAN, .placeholder = "1 + 2^2", .expression = true}
			),
			NULL, NULL
		  )
		),
		example(
		  ui, "A NumberBox with spin buttons (0–100).",
		  demo_card(
			ui,
			xtk_number(
			  ui,
			  (XtkNumberDesc) {
				.header = "Enter an integer:",
				.max    = 100,
				.step   = 1,
				.value  = m->quantity,
				.spin   = XTK_SPIN_INLINE,
				.change = xtk_msg(MSG_QUANTITY),
			  }
			),
			xtk_fmt(ui, "Quantity: %.0f", m->quantity), NULL
		  )
		),
		example(
		  ui, "A NumberBox with compact spin buttons.",
		  demo_card(
			ui,
			xtk_number(
			  ui,
			  (XtkNumberDesc) {
				.header      = "Enter an integer:",
				.description = "The spin buttons appear while the box has focus.",
				.value       = NAN,
				.step        = 1,
				.large_step  = 10,
				.spin        = XTK_SPIN_COMPACT,
			  }
			),
			NULL, NULL
		  )
		)
	  )
	);
}
