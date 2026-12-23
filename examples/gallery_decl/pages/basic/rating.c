#include "gallery.h"

static char const *rating_text(XtkUi *ui, double value) {
	return value >= 0.0 ? xtk_fmt(ui, "Value: %.0f", value) : "Unset (-1). Click a star to rate.";
}

XtkEl *page_rating(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "RatingControl",
		  "A star strip: hovering previews the prospective rating under the pointer, "
		  "a click commits, and re-clicking the current rating clears it back to "
		  "unset (-1)."
		),
		example(
		  ui, "An interactive RatingControl with a caption.",
		  demo_card(
			ui,
			xtk_rating(
			  ui,
			  (XtkRatingDesc) {
				.value            = m->rating_value,
				.is_clear_enabled = true,
				.caption          = "Your rating",
				.change           = xtk_msg(MSG_RATING),
			  }
			),
			rating_text(ui, m->rating_value), NULL
		  )
		),
		example(
		  ui, "Read-only, displaying a fractional average as a partial fill.",
		  demo_card(
			ui, xtk_rating(ui, (XtkRatingDesc) {.value = 3.5, .is_read_only = true, .caption = "154 ratings"}),
			"Value: 3.5", NULL
		  )
		),
		example(
		  ui, "Custom ItemInfo glyphs.",
		  demo_card(
			ui,
			xtk_rating(
			  ui,
			  (XtkRatingDesc) {
				.value            = m->rating_glyph,
				.is_clear_enabled = true,
				.glyph            = "\xEE\xAD\x92",
				.unset_glyph      = "\xEE\xAD\x91",
				.change           = xtk_msg(MSG_RATING_GLYPH),
			  }
			),
			rating_text(ui, m->rating_glyph), NULL
		  )
		)
	  )
	);
}
